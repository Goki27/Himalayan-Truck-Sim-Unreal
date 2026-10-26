// The autopilot of the core driving synthetic lanes through the vehicle core: straight, arc, climb, hairpin, standing start on a steep road. What a driver would feel is counted by the
// DriveMonitor (jolts, wheels in the air, roll, pitch against the grade, stuck, off the road, a fall). The real lanes of the whole map go through LaneDriveMain.cpp.
#include "HtsTest.h"
#include "LaneDrive.h"

using namespace HtsVeh;

namespace
{
	void Print(const char* Name, const DriveResult& R)
	{
		std::printf("    %-34s %s in %5.0f s, %5.0f m, mean %4.1f m/s, max %4.1f m/s, grade up to %4.1f %%, off the line up to %4.1f m, teleports %d, anomalies:", Name, R.bFinished ? "done" : "NOT FINISHED",
			R.Seconds, R.Length, R.MeanSpeed, R.MaxSpeed, R.MaxGradePct, R.MaxLateral, R.Teleports);
		for (int K = 0; K < DriveMonitor::KindCount; ++K) if (R.Mon.K[K].Count) std::printf(" %s %d (worst %.1f at s %.0f)", DriveMonitor::Name(K), R.Mon.K[K].Count, R.Mon.K[K].Worst, R.Mon.K[K].AtS);
		std::printf("  (%.1f us per step)\n", R.StepMicros);
	}
	int Total(const DriveResult& R) { int N = 0; for (int K = 0; K < DriveMonitor::KindCount; ++K) N += R.Mon.K[K].Count; return N; }
}

HTS_TEST(Drive_Straight_Flat)
{
	const Lane L = MakeLane(StraightPts(500.0), [](double) { return 0.0; });
	RibbonTerrain T(L);
	for (bool bSlip : { false, true })
	{
		DriveOptions O; O.bSlip = bSlip;
		const DriveResult R = DriveRoute(T, L, O);
		Print(bSlip ? "straight 500 m, slip" : "straight 500 m, legacy", R);
		HTS_CHECK(R.bFinished);
		HTS_CHECK(Total(R) == 0);
		HTS_CHECK(R.MaxLateral < 0.8);
		HTS_CHECK(R.MeanSpeed > 4.0);
	}
}

HTS_TEST(Drive_Arc_R40_And_R12)
{
	for (double Radius : { 40.0, 12.0 })
	{
		const Lane L = MakeLane(ArcPts(60.0, Radius, 180.0, 60.0), [](double) { return 0.0; });
		RibbonTerrain T(L);
		DriveOptions O;
		const DriveResult R = DriveRoute(T, L, O);
		char Name[64]; std::snprintf(Name, sizeof(Name), "180 degree arc, radius %.0f m", Radius);
		Print(Name, R);
		HTS_CHECK(R.bFinished);
		HTS_CHECK(R.Teleports == 0);
		HTS_CHECK(R.MaxLateral < 3.0);
		HTS_CHECK(Total(R) == 0);
	}
}

HTS_TEST(Drive_Climb_12pct_And_30pct)
{
	for (double Grade : { 0.12, 0.30 })
	{
		const Lane L = MakeLane(StraightPts(400.0), [Grade](double S) { return Grade * S; });
		RibbonTerrain T(L);
		DriveOptions O; O.CargoT = 8.0; O.bTractionAid = HtsTest::Setting("aid", "1") == "1";
		const DriveResult R = DriveRoute(T, L, O);
		char Name[64]; std::snprintf(Name, sizeof(Name), "climb %.0f %%, 8 t cargo, standing start", Grade * 100.0);
		Print(Name, R);
		HTS_CHECK(R.bFinished);
		HTS_CHECK(R.Teleports == 0);
		HTS_CHECK(R.MeanSpeed > 1.0);
	}
}

HTS_TEST(Drive_Hairpin_On_A_Climb)
{
	// a 180 degree hairpin of 11 m centre-line radius on a 12 % climb (the tightest a 6x4 can take inside a 7 m road), laden
	const std::vector<V2> P = ArcPts(80.0, 11.0, 180.0, 80.0);
	const Lane L = MakeLane(P, [](double S) { return 0.12 * S; }, 1, 3.5);
	RibbonTerrain T(L);
	DriveOptions O; O.CargoT = 8.0;
	const DriveResult R = DriveRoute(T, L, O);
	Print("hairpin R 11 m on 12 %, 8 t", R);
	HTS_CHECK(R.bFinished);
	HTS_CHECK(R.Teleports == 0);
	HTS_CHECK(R.MaxLateral < 3.5);
}

HTS_TEST(Drive_Hairpin_Too_Tight)
{
	// a 6 m radius hairpin: the truck (turning circle 7.7 m at the tandem) cannot follow it: the harness must SAY so (off the line, or a stuck / teleport), not pass it silently
	const Lane L = MakeLane(ArcPts(60.0, 6.0, 180.0, 60.0), [](double) { return 0.0; }, 1, 3.5);
	RibbonTerrain T(L);
	DriveOptions O;
	const DriveResult R = DriveRoute(T, L, O);
	Print("hairpin R 6 m (too tight)", R);
	HTS_CHECK(R.MaxLateral > 2.0 || R.Teleports > 0 || !R.bFinished);
}

HTS_TEST(Monitor_Chatter_Is_An_Oscillation_Not_A_Step)
{
	// pitch 4 Hz +-0.6 deg is shaking; a 1.2 Hz swing of +-3 deg (a normal bounce after a grade break) and a 3 deg step are not; a 6 Hz swing under the swing limit is not
	auto Run = [](const std::function<double(double)>& Pitch)
	{
		DriveMonitor M;
		const double Dt = 1.0 / 120.0;
		for (double T = 0.0; T < 12.0; T += Dt) M.Tick(Dt, T, 0.0, 6, 6, 0.0, Pitch(T), 8.0, 8.0, 0.0, T * 8.0, T * 8.0, 0.0);
		return M.K[DriveMonitor::Chatter].Count;
	};
	HTS_CHECK(Run([](double T) { return 0.6 * std::sin(TwoPi * 4.0 * T); }) > 0);
	HTS_CHECK(Run([](double T) { return 3.0 * std::sin(TwoPi * 1.2 * T); }) == 0);
	HTS_CHECK(Run([](double T) { return T > 7.0 ? 3.0 : 0.0; }) == 0);
	HTS_CHECK(Run([](double T) { return 0.1 * std::sin(TwoPi * 6.0 * T); }) == 0);
}

HTS_TEST(Drive_Gravel_Climb_Needs_The_Locks)
{
	// a gravel track at 20 % that leans 15 % to one side, the truck empty: the uphill wheels carry less, with open differentials they spin away and the truck stops and rolls back; the driver's lock
	// aid (both locks in while a wheel spins at crawl speed) gets it up. On gravel that does not lean the locks change nothing any more (the balance beam of the tandem keeps the wheels of a side
	// equally loaded): open and locked both climb 22 %, neither 24 %
	for (const bool bAid : { false, true })
	{
		const Lane L = MakeLane(StraightPts(300.0), [](double S) { return 0.20 * S; }, 5, 3.0);
		Terrain T = SlopedGround(0.20, 0.15);
		T.Surf = [](double, double) { return Surface::Gravel; };
		DriveOptions O; O.bTractionAid = bAid;
		const DriveResult R = DriveRoute(T, L, O);
		Print(bAid ? "gravel 20 % leaning 15 %, lock aid" : "gravel 20 % leaning 15 %, open diffs", R);
		if (bAid) { HTS_CHECK(R.bFinished); HTS_CHECK(R.Teleports == 0); }
		else HTS_CHECK(R.Teleports > 0 || !R.bFinished);
	}
}
