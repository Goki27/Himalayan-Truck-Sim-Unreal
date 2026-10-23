#pragma once

#include "CoreMinimal.h"

/**
 * The numeric helpers of the road builder. They do what the numpy calls of Tools/roads/network.py and Tools/kumaon/build_roads.py do (same formulas, same order of operations, the same edge cases),
 * so the C++ network can be compared with the Python one point by point. Game metres unless said otherwise.
 */
namespace HtsRoadBuildMath
{
	/** numpy's sum of a float64 array (first element plus the pairwise sum of the rest). */
	double NpSum(const double* A, int32 N);

	/** np.interp for one value (xp must not decrease): left of the first / right of the last xp the end values. */
	double NpInterp(double X, const double* Xp, const double* Fp, int32 N);

	/** np.linspace(0, Stop, N). */
	void NpLinspace(double Stop, int32 N, TArray<double>& Out);

	/** np.linspace(Start, Stop, N) (N >= 2). */
	void NpLinspaceRange(double Start, double Stop, int32 N, TArray<double>& Out);

	/** Python's round(v, digits): the decimal rounding of the exact binary value (ties to even), as the double nearest to that decimal. */
	double RoundPy(double V, int32 Digits);

	/** round(v, digits) as the integer number of units of 10^-digits (what the JSON text prints). */
	int64 RoundPyScaled(double V, int32 Digits);

	/** Python's x // w for floats (CPython float_divmod: exact floor of the true quotient, not floor(x / w)); the integer cell index of int(x // w). */
	double PyFloorDiv(double X, double W);
	FORCEINLINE int64 PyCell(double X, double W) { return static_cast<int64>(PyFloorDiv(X, W)); }

	/** np.arange(0.0, Stop, Step). */
	void NpArange(double Stop, double Step, TArray<double>& Out);

	/** np.pad(x, k, mode='reflect', reflect_type='odd') of one column: Out has N + 2k values. */
	void PadReflectOdd(const double* In, int32 N, int32 K, TArray<double>& Out);

	/** Douglas-Peucker on a game-metre polyline (the same points are kept whatever the order of the stack). */
	void DouglasPeucker(const TArray<FVector2d>& P, double Tol, TArray<FVector2d>& Out);

	/** Chaikin corner cutting, N rounds (stops when fewer than 3 points). */
	void Chaikin(TArray<FVector2d>& P, int32 Rounds);

	/** Resample every Step metres along the line (at least 2 points, the ends stay); OutT = distance along the line of every new point. */
	void Resample(const TArray<FVector2d>& P, double Step, TArray<FVector2d>& Out, TArray<double>& OutT);

	/** Gaussian smoothing along the line on a Step resample, ends fixed (build_roads.smooth_line). */
	void SmoothLine(const TArray<FVector2d>& P, double Sigma, double Step, TArray<FVector2d>& Out);

	/** build_roads.fit_profile: running mean over 30 m, ends pinned, slope clamped both ways (3 rounds). */
	void FitProfile(const TArray<double>& Zt, double Step, double GMax, double Za, double Zb, TArray<double>& Out);

	/** The base terrain of the landscape grid: float32 rows from the north-west corner, bilinear (build_roads.Terrain). */
	class FTerrain
	{
	public:
		bool LoadNpy(const FString& File, int32 ExpectedSize, double InCorner, double InQuad, FString& OutError);
		/** The same samples from memory (the self test). */
		void SetData(TArray<float>&& Data, int32 InSize, double InCorner, double InQuad);
		double Sample(double X, double Y) const;
		bool IsValid() const { return Z != nullptr; }
	private:
		TArray<uint8> Bytes;
		TArray<float> Own;
		const float* Z = nullptr;
		int32 N = 0;
		double Corner = 0.0, Quad = 2.0;
	};

	/** build_roads.junction_z: the mean of the terrain at the junction and eight points 7-10 m around it. Gx, Gy in game metres. */
	double JunctionHeight(const FTerrain& Terrain, double Gx, double Gy);
}
