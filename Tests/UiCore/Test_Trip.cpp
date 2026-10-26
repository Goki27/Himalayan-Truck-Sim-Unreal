#include "HtsTest.h"

#include <cmath>
#include <limits>

#include "Jobs/Core/HtsJobsTrip.h"

using namespace HtsJobs;

HTS_TEST(Trip_FirstPositionOnlyStartsTheMeter)
{
	TripMeter M;
	const TripMeter::Step S = M.Feed(10.0, 20.0, 30.0);
	HTS_CHECK_NEAR(S.Km, 0.0, 1e-12);
	HTS_CHECK_NEAR(S.ClimbUpM, 0.0, 1e-12);
	HTS_CHECK(!S.bJumped);
	HTS_CHECK_NEAR(M.TotalKm(), 0.0, 1e-12);
}

HTS_TEST(Trip_GameMetresBecomeRealKilometres)
{
	TripMeter M;                                  // 1:19 horizontally
	M.Feed(0.0, 0.0, 0.0);
	double Km = 0.0;
	for (int I = 1; I <= 20; ++I) Km += M.Feed(I * 50.0, 0.0, 0.0).Km;   // 1000 game metres in steps of 50
	HTS_CHECK_NEAR(Km, 19.0, 1e-9);
	HTS_CHECK_NEAR(M.TotalKm(), 19.0, 1e-9);
}

HTS_TEST(Trip_ClimbCountsUpAndTenTimesTheGameHeight)
{
	TripMeter M;                                  // 1:10 vertically
	M.Feed(0.0, 0.0, 0.0);
	for (int I = 1; I <= 10; ++I) M.Feed(I * 5.0, 0.0, I * 1.0);        // 10 game metres up
	HTS_CHECK_NEAR(M.TotalClimbM(), 100.0, 1e-6);
	for (int I = 1; I <= 10; ++I) M.Feed(50.0 + I * 5.0, 0.0, 10.0 - I * 1.0);   // and down again: the descent costs nothing
	HTS_CHECK_NEAR(M.TotalClimbM(), 100.0, 1e-6);
}

HTS_TEST(Trip_SuspensionJitterIsNotAClimb)
{
	TripMeter M;
	M.Feed(0.0, 0.0, 100.0);
	for (int I = 1; I <= 400; ++I) M.Feed(I * 1.0, 0.0, 100.0 + ((I % 2) ? 0.2 : -0.2));
	HTS_CHECK_NEAR(M.TotalClimbM(), 0.0, 1e-9);
	HTS_CHECK(M.TotalKm() > 7.0);
}

HTS_TEST(Trip_ASlowRealClimbIsStillCounted)
{
	TripMeter M;                                  // 0.01 m of game height per step: every single step is under the jitter limit
	M.Feed(0.0, 0.0, 0.0);
	for (int I = 1; I <= 400; ++I) M.Feed(I * 0.5, 0.0, I * 0.01);   // 4 game metres in all
	HTS_CHECK(M.TotalClimbM() >= 35.0 && M.TotalClimbM() <= 40.0 + 1e-9);   // at most one jitter band (0.5 game m = 5 m) is held back
}

HTS_TEST(Trip_ATeleportIsNotDriven)
{
	TripMeter M;
	M.Feed(0.0, 0.0, 0.0);
	const TripMeter::Step Jump = M.Feed(5000.0, 0.0, 400.0);
	HTS_CHECK(Jump.bJumped);
	HTS_CHECK_NEAR(Jump.Km, 0.0, 1e-12);
	HTS_CHECK_NEAR(Jump.ClimbUpM, 0.0, 1e-12);
	const TripMeter::Step Next = M.Feed(5010.0, 0.0, 400.0);       // from the new spot on, driving counts again
	HTS_CHECK(!Next.bJumped);
	HTS_CHECK_NEAR(Next.Km, 0.19, 1e-9);
}

HTS_TEST(Trip_NonFiniteInputChangesNothing)
{
	const double Nan = std::numeric_limits<double>::quiet_NaN(), Inf = std::numeric_limits<double>::infinity();
	TripMeter M;
	M.Feed(0.0, 0.0, 0.0);
	M.Feed(10.0, 0.0, 0.0);
	const double Before = M.TotalKm();
	HTS_CHECK_NEAR(M.Feed(Nan, 0.0, 0.0).Km, 0.0, 1e-12);
	HTS_CHECK_NEAR(M.Feed(0.0, Inf, 0.0).Km, 0.0, 1e-12);
	HTS_CHECK_NEAR(M.Feed(0.0, 0.0, -Inf).ClimbUpM, 0.0, 1e-12);
	HTS_CHECK_NEAR(M.TotalKm(), Before, 1e-12);
	HTS_CHECK_NEAR(M.Feed(20.0, 0.0, 0.0).Km, 0.19, 1e-9);       // the next good position continues from the last good one
}

HTS_TEST(Trip_ResetForgetsTheTrip)
{
	TripMeter M;
	M.Feed(0.0, 0.0, 0.0);
	M.Feed(100.0, 0.0, 5.0);
	M.Reset();
	HTS_CHECK_NEAR(M.TotalKm(), 0.0, 1e-12);
	HTS_CHECK_NEAR(M.TotalClimbM(), 0.0, 1e-12);
	HTS_CHECK_NEAR(M.Feed(9000.0, 0.0, 0.0).Km, 0.0, 1e-12);     // the first position after a reset only starts again, it is not a jump to count
}
