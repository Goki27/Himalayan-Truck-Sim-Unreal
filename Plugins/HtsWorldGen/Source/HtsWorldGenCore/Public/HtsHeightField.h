#pragma once

#include "CoreMinimal.h"
#include "HtsGeoRef.h"

/** A float height field over the landscape grid (game metres), e.g. the carved terrain: bilinear sampling in game coordinates. Shares the layout of the 16-bit heightmap. */
class HTSWORLDGENCORE_API FHtsHeightField
{
public:
	FHtsHeightField() {}
	FHtsHeightField(const FHtsGeoRef& InGeo, TArray<float>&& InData) : Geo(InGeo), N(InGeo.LandscapeVerts), Data(MoveTemp(InData)) { Corner = Geo.LandscapeCornerM(); Quad = Geo.LandscapeQuadM; }

	bool IsValid() const { return N > 0 && Data.Num() == static_cast<int64>(N) * N; }

	double At(double X, double Y) const
	{
		if (!IsValid()) return 0.0;
		const double U = FMath::Clamp((X - Corner) / Quad, 0.0, N - 1.0001);
		const double V = FMath::Clamp((Y - Corner) / Quad, 0.0, N - 1.0001);
		const int32 I = static_cast<int32>(U), J = static_cast<int32>(V);
		const double A = U - I, B = V - J;
		const int64 R0 = static_cast<int64>(J) * N, R1 = R0 + N;
		return (Data[R0 + I] * (1.0 - A) + Data[R0 + I + 1] * A) * (1.0 - B) + (Data[R1 + I] * (1.0 - A) + Data[R1 + I + 1] * A) * B;
	}

	const TArray<float>& Raw() const { return Data; }

	/** Reads a 16-bit raw heightmap (little endian, row-major, row 0 = north) as game heights in metres. */
	static bool LoadR16(const FString& File, const FHtsGeoRef& InGeo, FHtsHeightField& Out, FString& OutError);

private:
	FHtsGeoRef Geo;
	int32 N = 0;
	double Corner = 0.0, Quad = 2.0;
	TArray<float> Data;
};
