// Debris budget (World/Core/HtsDebris.h): at most N loose pieces simulate in the world, the oldest are retired first, every piece is retired after its lifetime, far pieces are never simulated.
#include "HtsTest.h"

#include <limits>
#include <vector>

#include "World/Core/HtsDebris.h"

using namespace HtsDebris;

HTS_TEST(Debris_TheOldestPiecesGoWhenTheBudgetIsFull)
{
	Budget B(3, 30.0);
	std::vector<int> Gone;
	for (int I = 1; I <= 5; ++I) { auto R = B.Add(I, I * 1.0, 10.0); Gone.insert(Gone.end(), R.begin(), R.end()); }
	HTS_CHECK_EQ(static_cast<int>(B.Alive()), 3);
	HTS_CHECK_EQ(static_cast<int>(Gone.size()), 2);
	HTS_CHECK_EQ(Gone[0], 1); HTS_CHECK_EQ(Gone[1], 2);          // oldest first
}

HTS_TEST(Debris_PiecesExpireAfterTheirLifetimeAndNotBefore)
{
	Budget B(10, 30.0);
	B.Add(1, 0.0, 10.0); B.Add(2, 20.0, 10.0);
	HTS_CHECK(B.Expire(29.9).empty());
	auto G = B.Expire(30.1);
	HTS_CHECK_EQ(static_cast<int>(G.size()), 1); HTS_CHECK_EQ(G[0], 1);
	HTS_CHECK_EQ(static_cast<int>(B.Alive()), 1);
}

HTS_TEST(Debris_FarPiecesAreNeverSimulatedAndHostileInputsAreSafe)
{
	Budget B(4, 30.0);
	HTS_CHECK(!B.Wants(500.0));                                   // beyond the simulate range: swap to static or skip
	HTS_CHECK(B.Wants(20.0));
	HTS_CHECK(!B.Wants(std::numeric_limits<double>::quiet_NaN()));
	HTS_CHECK(!B.Wants(-1.0));
	Budget Z(0, -5.0);                                            // broken settings fall back to sane ones
	HTS_CHECK(Z.Max() >= 1); HTS_CHECK(Z.LifetimeS() > 0.0);
	auto R = Z.Add(1, std::numeric_limits<double>::quiet_NaN(), 5.0);
	HTS_CHECK(Z.Alive() <= static_cast<size_t>(Z.Max()));
	(void)R;
}
