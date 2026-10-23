#include "HtsTest.h"

#include "HtsCoreTypes.h"
#include "HtsRandom.h"

using namespace Hts;

// ---- math helpers ---------------------------------------------------------------------------------------------------------

HTS_TEST(Types_ClampBounds)
{
	HTS_CHECK_EQ(Clamp(5.0, 0.0, 3.0), 3.0);
	HTS_CHECK_EQ(Clamp(-5.0, 0.0, 3.0), 0.0);
	HTS_CHECK_EQ(Clamp(2.0, 0.0, 3.0), 2.0);
	HTS_CHECK_EQ(Clamp01(1.5), 1.0);
	HTS_CHECK_EQ(Clamp01(-0.5), 0.0);
	HTS_CHECK_EQ(ClampInt(9, 0, 4), 4);
	HTS_CHECK_EQ(ClampInt(-9, 0, 4), 0);
}

HTS_TEST(Types_RoundHalfToEven)
{
	// The first version of the brain rounded half to even; sample indices of its tests depend on it.
	HTS_CHECK_EQ(RoundToInt(0.5), 0);
	HTS_CHECK_EQ(RoundToInt(1.5), 2);
	HTS_CHECK_EQ(RoundToInt(2.5), 2);
	HTS_CHECK_EQ(RoundToInt(-0.5), 0);
	HTS_CHECK_EQ(RoundToInt(-1.5), -2);
	HTS_CHECK_EQ(RoundToInt(2.4999), 2);
	HTS_CHECK_EQ(RoundToInt(2.5001), 3);
}

HTS_TEST(Types_MoveTowardsNeverOvershoots)
{
	HTS_CHECK_EQ(MoveTowards(0.0, 10.0, 3.0), 3.0);
	HTS_CHECK_EQ(MoveTowards(9.0, 10.0, 3.0), 10.0);
	HTS_CHECK_EQ(MoveTowards(10.0, 0.0, 3.0), 7.0);
	HTS_CHECK_EQ(MoveTowards(1.0, 0.0, 3.0), 0.0);
	HTS_CHECK_EQ(MoveTowards(5.0, 5.0, 0.0), 5.0);
	HTS_CHECK_EQ(MoveTowards(5.0, 6.0, 0.0), 5.0);
}

HTS_TEST(Types_SignOfZeroIsPositive)
{
	HTS_CHECK_EQ(Sign(0.0), 1.0);
	HTS_CHECK_EQ(Sign(-0.0), 1.0);
	HTS_CHECK_EQ(Sign(-3.0), -1.0);
	HTS_CHECK_EQ(Sign(3.0), 1.0);
}

HTS_TEST(Types_AngleDeltaWraps)
{
	HTS_CHECK_NEAR(AngleDelta(0.1, -0.1), 0.2, 1e-12);
	HTS_CHECK_NEAR(AngleDelta(Pi - 0.1, -Pi + 0.1), -0.2, 1e-12);
	HTS_CHECK_NEAR(AngleDelta(-Pi + 0.1, Pi - 0.1), 0.2, 1e-12);
	HTS_CHECK_NEAR(AngleDelta(10.0 * Pi + 0.3, 0.0), 0.3, 1e-9);
	HTS_CHECK_NEAR(AngleDelta(-10.0 * Pi - 0.3, 0.0), -0.3, 1e-9);
}

// ---- frame: x east, y south, left = (dy, -dx) --------------------------------------------------------------------------------

HTS_TEST(Types_LeftAndRightOfEast)
{
	const Vec2 East(1.0, 0.0);
	// Facing east in a frame with y pointing south, the left hand points north (y -1).
	HTS_CHECK_NEAR(East.Left().X, 0.0, 1e-12);
	HTS_CHECK_NEAR(East.Left().Y, -1.0, 1e-12);
	HTS_CHECK_NEAR(East.Right().Y, 1.0, 1e-12);
}

HTS_TEST(Types_HeadingGrowsWhenTurningRight)
{
	// East is 0; turning right (towards south, +y) must increase the heading.
	HTS_CHECK_NEAR(HeadingOf(Vec2(1.0, 0.0)), 0.0, 1e-12);
	HTS_CHECK_NEAR(HeadingOf(Vec2(0.0, 1.0)), Pi / 2.0, 1e-12);
	HTS_CHECK_NEAR(HeadingOf(Vec2(-1.0, 0.0)), Pi, 1e-12);
	HTS_CHECK_NEAR(HeadingOf(Vec2(0.0, -1.0)), -Pi / 2.0, 1e-12);
	const Vec2 D = DirOfHeading(0.7);
	HTS_CHECK_NEAR(D.X, std::cos(0.7), 1e-12);
	HTS_CHECK_NEAR(D.Y, std::sin(0.7), 1e-12);
}

HTS_TEST(Types_NormalizedOfZeroIsEast)
{
	const Vec2 Z(0.0, 0.0);
	HTS_CHECK_EQ(Z.Normalized().X, 1.0);
	HTS_CHECK_EQ(Z.Normalized().Y, 0.0);
	const Vec2 V(3.0, 4.0);
	HTS_CHECK_NEAR(V.Normalized().Length(), 1.0, 1e-12);
	HTS_CHECK_NEAR(V.Length(), 5.0, 1e-12);
	HTS_CHECK_NEAR(V.Cross(Vec2(1.0, 0.0)), -4.0, 1e-12);
}

// ---- random generator ----------------------------------------------------------------------------------------------------------

HTS_TEST(Random_SameSeedSameSequence)
{
	Rng A(42), B(42), C(43);
	bool bSame = true, bDiffer = false;
	for (int I = 0; I < 1000; ++I)
	{
		const uint32_t X = A.NextU32();
		if (X != B.NextU32()) bSame = false;
		if (X != C.NextU32()) bDiffer = true;
	}
	HTS_CHECK(bSame);
	HTS_CHECK(bDiffer);
}

HTS_TEST(Random_KnownPcgVector)
{
	// Reference output of PCG32 (pcg32_srandom(42, 54)) from the authors' demo program.
	Rng R(42, 54);
	const uint32_t Expected[6] = { 0xa15c02b7u, 0x7b47f409u, 0xba1d3330u, 0x83d2f293u, 0xbfa4784bu, 0xcbed606eu };
	for (int I = 0; I < 6; ++I) HTS_CHECK_EQ(R.NextU32(), Expected[I]);
}

HTS_TEST(Random_DoubleInUnitInterval)
{
	Rng R(7);
	double Min = 1.0, Max = 0.0, Sum = 0.0;
	const int N = 200000;
	for (int I = 0; I < N; ++I)
	{
		const double V = R.NextDouble();
		HTS_REQUIRE(V >= 0.0 && V < 1.0);
		Min = std::min(Min, V);
		Max = std::max(Max, V);
		Sum += V;
	}
	HTS_CHECK(Min < 0.001);
	HTS_CHECK(Max > 0.999);
	HTS_CHECK_NEAR(Sum / N, 0.5, 0.01);
}

HTS_TEST(Random_RangeIntBoundsAndCoverage)
{
	Rng R(11);
	int Count[7] = {};
	for (int I = 0; I < 70000; ++I)
	{
		const int V = R.RangeInt(-3, 3);
		HTS_REQUIRE(V >= -3 && V <= 3);
		++Count[V + 3];
	}
	for (int I = 0; I < 7; ++I) HTS_CHECK_MSG(Count[I] > 9000 && Count[I] < 11000, "bucket " + std::to_string(I));
	HTS_CHECK_EQ(R.RangeInt(5, 5), 5);
	HTS_CHECK_EQ(R.RangeInt(5, 2), 5);
	// The widest range must not overflow.
	for (int I = 0; I < 100; ++I) (void)R.RangeInt(std::numeric_limits<int>::min(), std::numeric_limits<int>::max());
}

HTS_TEST(Random_ChanceEdges)
{
	Rng R(3);
	int Hits0 = 0, Hits1 = 0, HitsNaN = 0, HitsHalf = 0;
	for (int I = 0; I < 10000; ++I)
	{
		Hits0 += R.Chance(0.0) ? 1 : 0;
		Hits1 += R.Chance(1.0) ? 1 : 0;
		HitsNaN += R.Chance(NoValue) ? 1 : 0;
		HitsHalf += R.Chance(0.5) ? 1 : 0;
	}
	HTS_CHECK_EQ(Hits0, 0);
	HTS_CHECK_EQ(Hits1, 10000);
	HTS_CHECK_EQ(HitsNaN, 0);
	HTS_CHECK(HitsHalf > 4700 && HitsHalf < 5300);
}

HTS_TEST(Random_GaussianMoments)
{
	Rng R(5);
	const int N = 200000;
	double Sum = 0.0, Sum2 = 0.0;
	for (int I = 0; I < N; ++I)
	{
		const double G = R.Gaussian();
		HTS_REQUIRE(IsFinite(G));
		Sum += G;
		Sum2 += G * G;
	}
	const double Mean = Sum / N;
	HTS_CHECK_NEAR(Mean, 0.0, 0.02);
	HTS_CHECK_NEAR(Sum2 / N - Mean * Mean, 1.0, 0.03);
}

HTS_TEST(Random_RangeReversedReturnsLo)
{
	Rng R(9);
	HTS_CHECK_EQ(R.Range(4.0, 4.0), 4.0);
	HTS_CHECK_EQ(R.Range(4.0, 2.0), 4.0);
	for (int I = 0; I < 1000; ++I)
	{
		const double V = R.Range(-2.0, 5.0);
		HTS_REQUIRE(V >= -2.0 && V < 5.0);
	}
}

HTS_TEST(Random_SplitStreamsDiffer)
{
	Rng A(77);
	Rng B = A.Split();
	int Same = 0;
	for (int I = 0; I < 1000; ++I) Same += (A.NextU32() == B.NextU32()) ? 1 : 0;
	HTS_CHECK(Same < 3);
}

HTS_TEST(Random_Fnv1aKnownValues)
{
	// FNV-1a 64: empty string is the offset basis; "a" and "foobar" are the published test vectors.
	HTS_CHECK_EQ(Fnv1a64("", 0), 0xcbf29ce484222325ULL);
	HTS_CHECK_EQ(Fnv1a64("a", 1), 0xaf63dc4c8601ec8cULL);
	HTS_CHECK_EQ(Fnv1a64("foobar", 6), 0x85944171f73967e8ULL);
}
