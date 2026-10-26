#include "HtsTest.h"

#include <cmath>
#include <limits>

#include "World/Core/HtsEnvMath.h"
#include "World/Core/HtsEnvTime.h"

using namespace HtsEnv;

HTS_TEST(EnvTime_KnownDayNumbers)
{
	HTS_CHECK_EQ(DaysFromCivil(1970, 1, 1), int64_t(0));
	HTS_CHECK_EQ(DaysFromCivil(2000, 1, 1), int64_t(10957));
	HTS_CHECK_EQ(DaysFromCivil(2000, 3, 1), int64_t(11017));
	HTS_CHECK_EQ(DaysFromCivil(2026, 10, 26), int64_t(20752));
	HTS_CHECK_EQ(DaysFromCivil(1969, 12, 31), int64_t(-1));
}

HTS_TEST(EnvTime_LeapYears)
{
	HTS_CHECK(IsLeapYear(2024));
	HTS_CHECK(IsLeapYear(2000));
	HTS_CHECK(!IsLeapYear(1900));
	HTS_CHECK(!IsLeapYear(2100));
	HTS_CHECK(!IsLeapYear(2026));
	HTS_CHECK_EQ(DaysInMonth(2024, 2), 29);
	HTS_CHECK_EQ(DaysInMonth(2026, 2), 28);
	HTS_CHECK_EQ(DaysInMonth(2026, 4), 30);
	HTS_CHECK_EQ(DaysInMonth(2026, 12), 31);
	HTS_CHECK_EQ(DaysInMonth(2026, 13), 31);   // a month out of range is clamped, never an out-of-bounds read
	HTS_CHECK_EQ(DaysInMonth(2026, 0), 31);
}

HTS_TEST(EnvTime_CivilRoundTripEveryDay_1900_2200)
{
	const int64_t First = DaysFromCivil(1900, 1, 1), Last = DaysFromCivil(2200, 12, 31);
	int64_t Prev = First - 1;
	for (int64_t D = First; D <= Last; ++D)
	{
		int Y, M, Dm;
		CivilFromDays(D, Y, M, Dm);
		HTS_REQUIRE(M >= 1 && M <= 12 && Dm >= 1 && Dm <= DaysInMonth(Y, M));
		HTS_REQUIRE(DaysFromCivil(Y, M, Dm) == D);
		HTS_REQUIRE(D == Prev + 1);
		Prev = D;
	}
}

HTS_TEST(EnvTime_AdvanceAcrossMidnightMonthYearAndLeapDay)
{
	Clock C = Clock::FromDate(2026, 12, 31, 23.0 + 59.0 / 60.0 + 30.0 / 3600.0);
	HTS_CHECK(C.Advance(60.0));
	HTS_CHECK_EQ(C.Year(), 2027);
	HTS_CHECK_EQ(C.Month(), 1);
	HTS_CHECK_EQ(C.DayOfMonth(), 1);
	HTS_CHECK_NEAR(C.SecOfDay, 30.0, 1e-6);

	Clock L = Clock::FromDate(2028, 2, 28, 23.5);
	L.Advance(3600.0);
	HTS_CHECK_EQ(L.Month(), 2);
	HTS_CHECK_EQ(L.DayOfMonth(), 29);   // 2028 is a leap year
	L.Advance(86400.0);
	HTS_CHECK_EQ(L.Month(), 3);
	HTS_CHECK_EQ(L.DayOfMonth(), 1);

	Clock N = Clock::FromDate(2027, 2, 28, 23.9);
	N.Advance(7200.0);
	HTS_CHECK_EQ(N.Month(), 3);
	HTS_CHECK_EQ(N.DayOfMonth(), 1);
}

HTS_TEST(EnvTime_DayOfYear)
{
	HTS_CHECK_EQ(Clock::FromDate(2026, 1, 1).DayOfYear(), 1);
	HTS_CHECK_EQ(Clock::FromDate(2026, 12, 31).DayOfYear(), 365);
	HTS_CHECK_EQ(Clock::FromDate(2028, 12, 31).DayOfYear(), 366);
	HTS_CHECK_EQ(Clock::FromDate(2026, 3, 1).DayOfYear(), 60);
}

HTS_TEST(EnvTime_FromDateClampsHostileInput)
{
	const Clock A = Clock::FromDate(2026, 13, 40, 12.0);
	HTS_CHECK_EQ(A.Month(), 12);
	HTS_CHECK_EQ(A.DayOfMonth(), 31);
	const Clock B = Clock::FromDate(2026, 0, 0, 12.0);
	HTS_CHECK_EQ(B.Month(), 1);
	HTS_CHECK_EQ(B.DayOfMonth(), 1);
	const Clock C = Clock::FromDate(2026, 2, 31, std::numeric_limits<double>::quiet_NaN());
	HTS_CHECK_EQ(C.DayOfMonth(), 28);
	HTS_CHECK_NEAR(C.Hour(), 12.0, 1e-9);
	const Clock D = Clock::FromDate(2026, 6, 1, 30.0);   // an hour past 24 wraps into the next day
	HTS_CHECK(D.SecOfDay >= 0.0 && D.SecOfDay < 86400.0);
	const Clock E = Clock::FromDate(2026, 6, 1, -3.0);
	HTS_CHECK(E.SecOfDay >= 0.0 && E.SecOfDay < 86400.0);
}

HTS_TEST(EnvTime_AdvanceRejectsNegativeNaNInfAndCutsHugeSteps)
{
	Clock C = Clock::FromDate(2026, 6, 1, 6.0);
	const Clock Before = C;
	HTS_CHECK(!C.Advance(-1.0));
	HTS_CHECK(!C.Advance(std::numeric_limits<double>::quiet_NaN()));
	HTS_CHECK(!C.Advance(-std::numeric_limits<double>::infinity()));
	HTS_CHECK_EQ(C.Day, Before.Day);
	HTS_CHECK_EQ(C.SecOfDay, Before.SecOfDay);
	HTS_CHECK(C.Advance(std::numeric_limits<double>::infinity()));   // cut to MaxAdvanceS, not ignored
	HTS_CHECK(C.Day - Before.Day <= 366);
	HTS_CHECK(C.Day - Before.Day >= 365);
	Clock H = Before;
	HTS_CHECK(H.Advance(1e300));
	HTS_CHECK(H.SecOfDay >= 0.0 && H.SecOfDay < 86400.0);
	HTS_CHECK(H.Advance(0.0));
}

HTS_TEST(EnvTime_ManySmallStepsEqualOneBigStep)
{
	Clock A = Clock::FromDate(2026, 1, 1, 0.0), B = A;
	for (int I = 0; I < 864000; ++I) A.Advance(0.1);   // ten days in 0.1 s steps
	B.Advance(864000.0 * 0.1);
	HTS_CHECK_EQ(A.Day, B.Day);
	HTS_CHECK_NEAR(A.SecOfDay, B.SecOfDay, 0.5);       // double rounding of 864000 additions stays under half a second
}

HTS_TEST(EnvTime_AbsSecondsRoundTrip)
{
	const Clock C = Clock::FromDate(2026, 10, 26, 18.25);
	const Clock D = Clock::FromAbsSeconds(C.AbsSeconds());
	HTS_CHECK_EQ(C.Day, D.Day);
	HTS_CHECK_NEAR(C.SecOfDay, D.SecOfDay, 1e-6);
	const Clock Neg = Clock::FromAbsSeconds(-1.0);   // one second before 1970
	HTS_CHECK_EQ(Neg.Day, int64_t(-1));
	HTS_CHECK_NEAR(Neg.SecOfDay, 86399.0, 1e-9);
	const Clock Bad = Clock::FromAbsSeconds(std::numeric_limits<double>::quiet_NaN());
	HTS_CHECK(Bad.SecOfDay >= 0.0 && Bad.SecOfDay < 86400.0);
}

HTS_TEST(EnvMath_HashIsStableAndSpread)
{
	HTS_CHECK_EQ(Hash(1, 2, 3), Hash(1, 2, 3));
	HTS_CHECK(Hash(1, 2, 3) != Hash(1, 2, 4));
	HTS_CHECK(Hash(1, 2, 3) != Hash(2, 2, 3));
	double Sum = 0.0;
	const int N = 20000;
	for (int I = 0; I < N; ++I)
	{
		const double U = Unit(Hash(7, static_cast<uint64_t>(I)));
		HTS_REQUIRE(U >= 0.0 && U < 1.0);
		Sum += U;
	}
	HTS_CHECK_NEAR(Sum / N, 0.5, 0.01);
	// the smooth noise stays in [0,1] and is continuous
	double Prev = ValueNoise(5, 1, 0.0, 60.0);
	for (int I = 1; I < 5000; ++I)
	{
		const double V = ValueNoise(5, 1, I * 1.0, 60.0);
		HTS_REQUIRE(V >= 0.0 && V <= 1.0);
		HTS_REQUIRE(std::fabs(V - Prev) < 0.1);
		Prev = V;
	}
}

HTS_TEST(EnvMath_SafeClampsEatNaN)
{
	const double NaN = std::numeric_limits<double>::quiet_NaN();
	HTS_CHECK_EQ(Clamp01(NaN), 0.0);
	HTS_CHECK_EQ(Clamp(NaN, 2.0, 3.0), 2.0);
	HTS_CHECK_EQ(Finite(NaN, 4.0), 4.0);
	HTS_CHECK_EQ(Finite(std::numeric_limits<double>::infinity(), 4.0), 4.0);
	HTS_CHECK_NEAR(Wrap360(-90.0), 270.0, 1e-9);
	HTS_CHECK_NEAR(Wrap360(725.0), 5.0, 1e-9);
	HTS_CHECK_NEAR(Wrap360(NaN), 0.0, 1e-9);
	HTS_CHECK_EQ(Smooth(0.0, 1.0, -5.0), 0.0);
	HTS_CHECK_EQ(Smooth(0.0, 1.0, 5.0), 1.0);
	HTS_CHECK_NEAR(Smooth(0.0, 1.0, 0.5), 0.5, 1e-12);
	HTS_CHECK_EQ(Smooth(1.0, 1.0, 1.0), 1.0);   // a zero-width edge is a step, not a division by zero
}
