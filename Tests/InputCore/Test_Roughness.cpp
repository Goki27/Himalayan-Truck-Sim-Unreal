#include "HtsTest.h"

#include <cmath>
#include <limits>
#include <vector>

#include "Input/Core/HtsInpFfb.h"

using namespace HtsInp;

namespace
{
	constexpr double NaN = std::numeric_limits<double>::quiet_NaN();
	constexpr double Dt = 1.0 / 60.0;
	const double Pi = 3.14159265358979323846;

	double Settle(RoughnessEstimator& R, const std::vector<double>& Base, double RelAmp, double Hz, double Seconds)
	{
		double V = 0.0;
		for (double T = 0.0; T < Seconds; T += Dt)
		{
			std::vector<double> L = Base;
			for (double& X : L) X *= 1.0 + RelAmp * std::sin(2.0 * Pi * Hz * T);
			V = R.Update(Dt, L.data(), static_cast<int>(L.size()));
		}
		return V;
	}
}

HTS_TEST(Roughness_SteadyLoadsAreSmooth)
{
	RoughnessEstimator R;
	const std::vector<double> Loads = { 50000.0, 50000.0, 80000.0, 80000.0, 80000.0, 80000.0 };     // uneven between axles, as a loaded truck is
	HTS_CHECK_NEAR(Settle(R, Loads, 0.0, 1.0, 3.0), 0.0, 1e-9);
}

HTS_TEST(Roughness_ShakingLoadsAreRough)
{
	RoughnessEstimator R;
	const std::vector<double> Loads = { 50000.0, 50000.0, 80000.0, 80000.0 };
	const double Mild = Settle(R, Loads, 0.05, 8.0, 2.0);
	RoughnessEstimator R2;
	const double Hard = Settle(R2, Loads, 0.30, 8.0, 2.0);
	HTS_CHECK(Mild > 0.0 && Hard > Mild);
	HTS_CHECK(Hard <= 1.0 && Hard > 0.5);
}

HTS_TEST(Roughness_SlowBodyRollIsNotRoughness)
{
	RoughnessEstimator R;
	const std::vector<double> Loads = { 60000.0, 60000.0, 60000.0, 60000.0 };
	HTS_CHECK(Settle(R, Loads, 0.2, 0.2, 10.0) < 0.2);                          // a 20 % load swing every 5 s is a hill, not a bumpy road
}

HTS_TEST(Roughness_HostileLoads)
{
	RoughnessEstimator R;
	HTS_CHECK_NEAR(R.Update(Dt, nullptr, 0), 0.0, 0.0);
	const double Bad[] = { NaN, -5.0, 1.0e30, 0.0 };
	for (int I = 0; I < 100; ++I)
	{
		const double V = R.Update(Dt, Bad, 4);
		HTS_CHECK(std::isfinite(V) && V >= 0.0 && V <= 1.0);
	}
	const double One[] = { 100000.0 };
	for (int I = 0; I < 100; ++I) { const double V = R.Update(NaN, One, 1); HTS_CHECK(std::isfinite(V) && V >= 0.0 && V <= 1.0); }
	std::vector<double> Many(500, 1000.0);
	HTS_CHECK(R.Update(Dt, Many.data(), 500) >= 0.0);                           // more wheels than any truck has
	HTS_CHECK(R.Update(Dt, One, -3) >= 0.0);
}

HTS_TEST(Roughness_AWheelThatLeavesTheGroundIsAJolt)
{
	RoughnessEstimator R;
	std::vector<double> Loads = { 60000.0, 60000.0, 60000.0, 60000.0 };
	Settle(R, Loads, 0.0, 1.0, 1.0);
	double Peak = 0.0;
	for (int I = 0; I < 30; ++I) { Loads[0] = I % 6 < 3 ? 0.0 : 60000.0; Peak = std::max(Peak, R.Update(Dt, Loads.data(), 4)); }
	HTS_CHECK(Peak > 0.3);
}
