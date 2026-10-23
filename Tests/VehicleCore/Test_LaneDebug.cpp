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
		// the speed plan of the autopilot along the same stretch: station, radius of the circle through three stations 6 m apart, planned speed
		{
			std::vector<V2> Pts(L.N());
			std::vector<double> Lim(L.N());
			for (size_t K = 0; K < L.N(); ++K) { Pts[K] = V2{ L.X[K], L.Y[K] }; Lim[K] = std::min(16.0, L.SpeedKmh / 3.6 + 2.0); }
			AutopilotParams AP;
			Route Rt;
			Rt.Build(Pts, Lim, AP);
			for (size_t K = 0; K < Rt.P.size(); ++K)
			{
				if (Rt.S[K] < S0 || Rt.S[K] > S1) continue;
				const V2 A = Rt.At(Rt.S[K] - 3.0), B = Rt.P[K], C = Rt.At(Rt.S[K] + 3.0);
				const double Ab = std::hypot(B.X - A.X, B.Y - A.Y), Bc = std::hypot(C.X - B.X, C.Y - B.Y), Ca = std::hypot(A.X - C.X, A.Y - C.Y);
				const double Area2 = std::fabs((B.X - A.X) * (C.Y - A.Y) - (B.Y - A.Y) * (C.X - A.X));
				const double Rad = Area2 > 1e-6 ? Ab * Bc * Ca / (2.0 * Area2) : 1e9;
				std::printf("    plan s %6.1f radius %7.1f m planned speed %5.2f m/s\n", Rt.S[K], Rad, Rt.Speed[K]);
			}
		}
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
