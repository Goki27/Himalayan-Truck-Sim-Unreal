// Debug probe of the ribbon ground on one real lane (run with --filter LaneDebug --set lanes=<file.hln> --set uid=64337 --set dir=-1 --set s0=50 --set s1=70): prints the height of the
// ground across the lane every metre, to find steps in the ground the truck would meet. Not part of the regular run.
#include "HtsTest.h"
#include "LaneDrive.h"

using namespace HtsVeh;

HTS_TEST(LaneDebug_Probe)
{
	const std::string Path = HtsTest::Setting("lanes");
	if (Path.empty()) return;
	std::vector<Lane> All;
	HTS_REQUIRE(ReadLanes(Path, All));
	const int Uid = std::atoi(HtsTest::Setting("uid", "0").c_str()), Dir = std::atoi(HtsTest::Setting("dir", "1").c_str());
	const double S0 = std::atof(HtsTest::Setting("s0", "0").c_str()), S1 = std::atof(HtsTest::Setting("s1", "30").c_str());
	for (const Lane& L : All)
	{
		if (L.Uid != Uid || L.Dir != Dir) continue;
		RibbonTerrain T(L);
		double Acc = 0.0;
		for (size_t I = 1; I < L.N(); ++I)
		{
			const double Ds = std::hypot(double(L.X[I] - L.X[I - 1]), double(L.Y[I] - L.Y[I - 1]));
			Acc += Ds;
			if (Acc < S0 || Acc > S1) continue;
			const double Hx = (L.X[I] - L.X[I - 1]) / Ds, Hy = (L.Y[I] - L.Y[I - 1]) / Ds;
			const double Lx = Hy, Ly = -Hx;               // left of travel
			std::printf("    s %6.1f centre z %7.2f |", Acc, double(L.Z[I]));
			for (double Off : { -4.0, -2.5, -1.5, 0.0, 1.5, 2.5, 4.0 })
			{
				const double X = L.X[I] + Lx * Off, Y = L.Y[I] + Ly * Off;
				std::printf(" %+4.1f:%7.2f", Off, T.Height(X, Y));
			}
			std::printf("\n");
		}
		return;
	}
	HTS_FAIL("lane not found");
}
