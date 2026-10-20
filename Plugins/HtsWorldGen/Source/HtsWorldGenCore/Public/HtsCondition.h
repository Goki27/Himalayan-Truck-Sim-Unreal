#pragma once

#include "CoreMinimal.h"

/** Small deterministic random generator (PCG32): the same seed gives the same numbers on every machine and thread. */
struct HTSWORLDGENCORE_API FHtsRandom
{
	uint64 State = 0x853c49e6748fea9bULL;
	uint64 Inc = 0xda3e39cb94b95bdbULL;

	explicit FHtsRandom(uint64 Seed = 1) { State = 0; Inc = (Seed << 1u) | 1u; Next(); State += 0x853c49e6748fea9bULL ^ Seed; Next(); }

	uint32 Next()
	{
		const uint64 Old = State;
		State = Old * 6364136223846793005ULL + Inc;
		const uint32 X = static_cast<uint32>(((Old >> 18u) ^ Old) >> 27u);
		const uint32 R = static_cast<uint32>(Old >> 59u);
		return (X >> R) | (X << ((~R + 1u) & 31u));
	}
	double Uniform() { return (static_cast<double>(Next()) + 0.5) / 4294967296.0; }                    // (0, 1)
	double Uniform(double A, double B) { return A + (B - A) * Uniform(); }
	double Normal(double Mean, double Sd);
	double Gamma(double Shape);
	double Beta(double A, double B);
	int32 Poisson(double Lambda);
	int32 Range(int32 Lo, int32 HiExclusive) { return Lo + static_cast<int32>(Next() % static_cast<uint32>(FMath::Max(1, HiExclusive - Lo))); }
};

/**
 * How broken a road is, stretch by stretch (port of Tools/roads/condition.py): a deterministic condition profile c(s) in [0, 1] along the road (0 fresh asphalt, 1 broken / off-road),
 * events (crumbled edge, washout, debris) and potholes, turned into vertex data for the road material and real geometry in the poor stretches.
 * Same model and constants as the Python; the random numbers differ (different generator), so the wear pattern of a given road is another one.
 */
class HTSWORLDGENCORE_API FHtsCondition
{
public:
	FHtsCondition(double Length, int32 Cls, double Hw, uint64 Seed, const FString& Surface, const FString& Smoothness, double GridStation, double GridColumn, double MinStep);

	/** Condition at stations s. */
	double At(double S) const;
	/** Station spacing along the road: 2.5 m on good road, down to MinStep where the surface is broken. */
	double StationStep(double S) const;
	/** Vertical displacement (m) at stations S (n) and lateral offsets Lat (m): returns n * m values, row-major (station, column). */
	void Displace(const TArray<double>& S, const TArray<double>& Lat, double Half, double Hw, TArray<double>& OutDz);
	/** RGBA8 vertex data at (station, lateral offset): R wear, G edge dirt, B gravel / dirt blend, A 255. */
	FColor VertexData(double S, double Lat, double Half) const;

	bool IsUnpaved() const { return bUnpaved; }

private:
	struct FEvent { int32 Kind; double S0, S1; int32 Side; double Depth; };       // Kind: 0 bite, 1 washout, 2 debris
	FHtsRandom Rng;
	int32 Cls;
	double Hw, Length, GridStation, GridColumn, MinStepM;
	bool bUnpaved = false;
	TArray<double> Knots, Vals;
	double RoadOff = 0.0;
	TArray<FEvent> Events;
	TArray<FVector4d> Potholes;                    // (s, lateral, radius, depth)
	bool bPotholesMade = false;

	void MakePotholes();
};
