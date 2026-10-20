#pragma once

#include "CoreMinimal.h"
#include "HtsGeoRef.h"

/** The terrain as the generator sees it: a 16-bit raw heightmap (Data/Generated/kumaon_base.r16, little endian, row-major, row 0 = north) sampled bilinearly in game metres. */
class HTSWORLDGENCORE_API FHtsHeightmap
{
public:
	bool Load(const FString& R16File, const FHtsGeoRef& InGeo, FString& OutError);

	bool IsValid() const { return N > 0; }

	/** Game height (m) at a game position (bilinear, clamped to the landscape). */
	double SampleZ(double GameX, double GameY) const;

	int32 Size() const { return N; }

private:
	int32 N = 0;
	double Corner = 0.0;
	double Quad = 2.0;
	FHtsGeoRef Geo;
	TArray<uint16> Data;
};
