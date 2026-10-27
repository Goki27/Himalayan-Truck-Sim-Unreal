// The hero road of the game (Kathgodam -> Nainital, 1,259 m, 147 m of climb, the route of the editor's hands-free drive of 2026-10-26) driven offline: the route of the drive arguments file with the
// heights and edges of the road graph under it (data/hero_kathgodam_nainital.hln, made by run_hero_export.bat from scratch/uk_out/fin6/road_graph.json), the game's Yak 6x4 (catalogue spec, feel profile,
// slip driveline, traction control, hill-start hold, brakes sized for the laden truck) and the autopilot of the core, as the pawn's route drive runs them. The ground is the graph's ribbon, not the
// level's meshes: it shows what the truck and the driver make of the geometry (the editor drive adds the seams and holes of the level).
// The playtest in the editor (2026-10-26, PLAYTEST_REPORT_2026-10-26.txt): 583 m in 180 s, uphill 7-18 km/h at full throttle, the box hunting 3-4-1-2-5-1, two stuck events, 7 jolts, 8 airborne.
#include "HtsTest.h"
#include "LaneDrive.h"

using namespace HtsVeh;

namespace
{
	std::string HeroFile()
	{
		std::string P = __FILE__;
		for (char& C : P) if (C == '\\') C = '/';
		return P.substr(0, P.rfind('/') + 1) + "data/hero_kathgodam_nainital.hln";
	}

	void PrintHero(const char* Name, const DriveResult& R)
	{
		std::printf("    %-22s %s %5.0f m of %5.0f m in %5.1f s, mean %4.1f m/s, max %4.1f m/s, shifts up %d down %d, quick reversals %d, first gear at the redline %.1f s, teleports %d, anomalies:",
			Name, R.bFinished ? "done" : "NOT FINISHED", R.Distance, R.Length, R.Seconds, R.MeanSpeed, R.MaxSpeed, R.Upshifts, R.Downshifts, R.QuickReversals, R.SecondsInFirstAtRedline, R.Teleports);
		for (int K = 0; K < DriveMonitor::KindCount; ++K) if (R.Mon.K[K].Count) std::printf(" %s %d (worst %.1f at s %.0f)", DriveMonitor::Name(K), R.Mon.K[K].Count, R.Mon.K[K].Worst, R.Mon.K[K].AtS);
		std::printf("  (%.1f us per step)\n", R.StepMicros);
	}
}

// the route file itself: the length and the climb of the editor's route, and where its tightest bends and steepest pitches are (the places the drive below has to get through)
HTS_TEST(Hero_Route_Geometry)
{
	std::vector<Lane> Lanes;
	HTS_REQUIRE(ReadLanes(HeroFile(), Lanes) && Lanes.size() == 1);
	const Lane& L = Lanes[0];
	std::vector<double> S(L.N(), 0.0);
	for (size_t I = 1; I < L.N(); ++I) S[I] = S[I - 1] + std::hypot(double(L.X[I] - L.X[I - 1]), double(L.Y[I] - L.Y[I - 1]));
	auto At = [&](double Sq, double& X, double& Y, double& Z)
	{
		size_t I = 1;
		while (I + 1 < L.N() && S[I] < Sq) ++I;
		const double T = Clamp((Sq - S[I - 1]) / std::max(1e-6, S[I] - S[I - 1]), 0.0, 1.0);
		X = L.X[I - 1] + (L.X[I] - L.X[I - 1]) * T; Y = L.Y[I - 1] + (L.Y[I] - L.Y[I - 1]) * T; Z = L.Z[I - 1] + (L.Z[I] - L.Z[I - 1]) * T;
	};
	// radius of the circle through the points 5 m behind, here and 5 m ahead; the grade over 10 m
	struct Place { double S, R, Grade; };
	std::vector<Place> P;
	for (double Sq = 5.0; Sq < S.back() - 5.0; Sq += 1.0)
	{
		double X0, Y0, Z0, X1, Y1, Z1, X2, Y2, Z2;
		At(Sq - 5.0, X0, Y0, Z0); At(Sq, X1, Y1, Z1); At(Sq + 5.0, X2, Y2, Z2);
		const double A = std::hypot(X1 - X0, Y1 - Y0), B = std::hypot(X2 - X1, Y2 - Y1), C = std::hypot(X2 - X0, Y2 - Y0);
		const double Area2 = std::fabs((X1 - X0) * (Y2 - Y0) - (Y1 - Y0) * (X2 - X0));
		P.push_back(Place{ Sq, Area2 > 1e-6 ? A * B * C / (2.0 * Area2) : 1e6, (Z2 - Z0) / 10.0 * 100.0 });
	}
	double Climb = 0.0;
	for (size_t I = 1; I < L.N(); ++I) Climb += std::max(0.0, double(L.Z[I] - L.Z[I - 1]));
	std::printf("    %.0f m, climbs %.0f m, %.1f %% on average\n", S.back(), Climb, (L.Z.back() - L.Z.front()) / S.back() * 100.0);
	std::vector<Place> Bends = P;
	std::sort(Bends.begin(), Bends.end(), [](const Place& A, const Place& B) { return A.R < B.R; });
	std::printf("    tightest bends (radius through +-5 m; the Yak, the KrAZ-250, turns on 12 m at the outer front wheel at full lock):");
	double LastS = -100.0; int Shown = 0;
	std::vector<double> ShownS;
	for (const Place& B : Bends)
	{
		bool bNear = false;
		for (double Q : ShownS) bNear |= std::fabs(Q - B.S) < 15.0;
		if (bNear) continue;
		ShownS.push_back(B.S);
		double Bx, By, Bz;
		At(B.S, Bx, By, Bz);
		std::printf(" s %.0f r %.1f m at (%.0f, %.0f) (grade %.0f %%);", B.S, B.R, Bx, By, B.Grade);
		LastS = B.S;
		if (++Shown == 8) break;
	}
	std::printf("\n");
	(void)LastS;
	std::sort(P.begin(), P.end(), [](const Place& A, const Place& B) { return A.Grade > B.Grade; });
	std::printf("    steepest pitches over 10 m: s %.0f %.0f %%, s %.0f %.0f %%, s %.0f %.0f %%\n", P[0].S, P[0].Grade, P[1].S, P[1].Grade, P[2].S, P[2].Grade);
	// the time the speed plan itself asks for (the autopilot's: route speed 12 m/s, bends at 2.2 m/s2 sideways, braking at 1.5 m/s2): a truck that followed the plan exactly, with no climb limit
	{
		std::vector<V2> Pts(L.N());
		for (size_t I = 0; I < L.N(); ++I) Pts[I] = V2{ L.X[I], L.Y[I] };
		AutopilotParams AP;
		AP.RouteSpeed = 12.0;
		Autopilot Pilot;
		Pilot.Start(Pts, std::vector<double>(Pts.size(), 12.0), AP);
		double T = 0.0, Slow = 0.0;
		for (size_t I = 1; I < Pilot.R.S.size(); ++I)
		{
			const double V = std::max(0.5, 0.5 * (Pilot.R.Speed[I] + Pilot.R.Speed[I - 1]));
			T += (Pilot.R.S[I] - Pilot.R.S[I - 1]) / V;
			if (V < 4.0) Slow += Pilot.R.S[I] - Pilot.R.S[I - 1];
		}
		std::printf("    the speed plan alone (12 m/s, bends at 2.2 m/s2): %.0f s, %.0f m of it under 4 m/s\n", T, Slow);
	}
	HTS_CHECK(std::fabs(S.back() - 1259.0) < 5.0);
	HTS_CHECK(std::fabs(Climb - 147.0) < 10.0);
}

HTS_TEST(Hero_Route_Kathgodam_Nainital_Empty_And_Laden)
{
	std::vector<Lane> Lanes;
	HTS_REQUIRE(ReadLanes(HeroFile(), Lanes) && Lanes.size() == 1);
	const Lane& L = Lanes[0];
	RibbonTerrain T(L);
	for (const double Cargo : { 0.0, YakCargoT })
	{
		DriveOptions O;
		O.CargoT = Cargo;
		O.RouteSpeed = 12.0;                  // the route speed of the editor drive
		O.MaxSeconds = 400.0;
		O.ExcusedS = { { 680.0, 730.0 }, { 775.0, 815.0 } };    // the two undrivable bends (below)
		const DriveResult R = DriveRoute(T, L, O);
		PrintHero(Cargo > 0.0 ? "laden 24.0 t" : "empty 11.2 t", R);
		std::printf("      the box on its own (no brake, the planned speed steady): %d reversals; put back at s", R.SteadyReversals);
		for (const double Sq : R.TeleportS) std::printf(" %.0f", Sq);
		std::printf("\n");
		HTS_CHECK(R.bFinished);
		// the route has two bends of 2.5 m radius (a junction connector that doubles back at s 691 and s 788: Hero_Route_Geometry): no 6x4 turns there without a three-point turn, which the autopilot
		// does not do; the truck runs wide off the pad and is put back. Anywhere else a put-back is a failure of the truck
		for (const double Sq : R.TeleportS) HTS_CHECK_MSG((Sq > 680.0 && Sq < 730.0) || (Sq > 775.0 && Sq < 815.0), "a put-back away from the two undrivable bends, at s " + HtsTest::Show(Sq));
		HTS_CHECK_EQ(R.Mon.K[DriveMonitor::Stuck].Count, 0);
		// the playtest: 25 s and more; an upshift waits 3 s after a downshift (the shift map's hysteresis), so a few seconds after a pitch eases are right. Laden (24 t) the KrAZ-250 needs first on the
		// pitches over 14 % (second gives 36 kN at the rated speed) and keeps it while the grade stays over about 11 % (the 1-2 shift on a climb would land under 850 rpm): first at its 8.8 km/h there
		// is the truck, not the box
		HTS_CHECK_MSG(R.SecondsInFirstAtRedline < (Cargo > 0.0 ? 30.0 : 5.0), "first gear at the redline for " + HtsTest::Show(R.SecondsInFirstAtRedline) + " s");
		HTS_CHECK(R.SteadyReversals <= 1);
		std::printf("      at the two undrivable bends:");
		for (int K = 0; K < DriveMonitor::KindCount; ++K) if (R.Excused.K[K].Count) std::printf(" %s %d", DriveMonitor::Name(K), R.Excused.K[K].Count);
		std::printf("\n");
		// everywhere else: what a driver would feel as a fault of the truck
		for (const int K : { DriveMonitor::Jolt, DriveMonitor::Airborne, DriveMonitor::Roll, DriveMonitor::Fall, DriveMonitor::OffRoad, DriveMonitor::Runaway })
			HTS_CHECK_MSG(R.Mon.K[K].Count == 0, std::string(DriveMonitor::Name(K)) + " away from the undrivable bends, worst at s " + HtsTest::Show(R.Mon.K[K].AtS));
		// the speed plan alone takes 205 s (Hero_Route_Geometry; 158 s until 2026-10-27, when its bends were read at half their curvature: 4.4 m/s2 sideways, not 2.2); the climbs and the pull-aways
		// add to it. A real truck on the Kathgodam - Nainital road averages about 20-25 km/h: 180-225 s for 1,259 m, timed outside the two undrivable bends (how long a crash and a put-back there take is
		// not the truck's). The route climbs 11.5 % on average (the map's 1:10 vertical scale doubles the real grades): the KrAZ-250's 176 kW hold the empty truck at 28-30 km/h in third on 12 %, the
		// laden one at 8.8 km/h in first or 14-16 km/h in second (Gearbox_Full_Throttle_Climb_12pct): the empty truck keeps to its plan (the plan plus 10 s), laden 12-14 km/h (the main chat,
		// 2026-10-27: "laden 12 % about 12-15 km/h is fine"; the first story job runs unladen or lightly laden). With the bends at 2.2 m/s2 the empty truck averages 19 km/h on the whole route, a
		// little under the real 20-25: the planned sideways acceleration (a design value) now sets the time
		std::printf("      %.0f s outside the two undrivable bends (%.0f s there)\n", R.Seconds - R.ExcusedSeconds, R.ExcusedSeconds);
		if (Cargo == 0.0) HTS_CHECK(R.Seconds - R.ExcusedSeconds < 215.0);
		else HTS_CHECK(R.Seconds - R.ExcusedSeconds < 350.0);
	}
}

// ---- the same road the other way: Nainital -> Kathgodam, 147 m down at 11.5 % on average (the map's 1:10 vertical doubles the real grades), empty and laden, the autopilot and the game's automatic with
// the exhaust brake on the pedal (the KrAZ's flap, the GSRS engine drag). A descent must not run away, must not fade, and the brakes stay under the GSRS limit (260 C, where our fade starts). (derived) all of
// the 24 t x g x 147 m = 34.6 MJ into the 235 kJ/K of the drums would be +147 K: the engine and the rolling resistance must take a good share of it
HTS_TEST(Hero_Route_Descent_Brakes_Stay_Cool)
{
	std::vector<Lane> Lanes;
	HTS_REQUIRE(ReadLanes(HeroFile(), Lanes) && Lanes.size() == 1);
	Lane L = Lanes[0];
	for (std::vector<float>* C : { &L.X, &L.Y, &L.Z, &L.EL, &L.ER, &L.VL, &L.VR, &L.BL, &L.BR, &L.DL, &L.DR, &L.Curv, &L.Grade }) std::reverse(C->begin(), C->end());
	std::swap(L.EL, L.ER); std::swap(L.VL, L.VR); std::swap(L.BL, L.BR); std::swap(L.DL, L.DR);
	for (float& C : L.Curv) C = -C;
	for (float& Gr : L.Grade) Gr = -Gr;
	const double Len = L.Length();
	RibbonTerrain T(L);
	for (const double Cargo : { 0.0, YakCargoT })
	{
		DriveOptions O;
		O.CargoT = Cargo;
		O.RouteSpeed = 12.0;
		O.MaxSeconds = 400.0;
		// the two undrivable bends (s 691 and 788 of the forward route), counted from this end, with the stretch after them where a truck that ran wide finds the road again (the forward windows: 11-13 m
		// before the bend, 27-39 m after it)
		O.ExcusedS = { { Len - 788.0 - 13.0, Len - 788.0 + 27.0 }, { Len - 691.0 - 11.0, Len - 691.0 + 39.0 } };
		const DriveResult R = DriveRoute(T, L, O);
		PrintHero(Cargo > 0.0 ? "down, laden 24.0 t" : "down, empty 11.2 t", R);
		std::printf("      drums up to %.0f C, effectiveness down to %.2f, fastest %.1f m/s; the box on its own (no brake, the planned speed steady): %d reversals\n", R.MaxBrakeTemp, R.MinBrakeEff, R.MaxSpeed, R.SteadyReversals);
		HTS_CHECK(R.bFinished);
		HTS_CHECK_MSG(R.SteadyReversals <= 1, "the box hunts on the descent: " + HtsTest::Show(R.SteadyReversals) + " reversals (it was 4-5-4 every half minute before the descent hold of the upshift)");
		HTS_CHECK_MSG(R.Mon.K[DriveMonitor::Runaway].Count == 0, "a runaway on the descent");
		HTS_CHECK_MSG(R.Mon.K[DriveMonitor::Fade].Count == 0, "fade on the descent");
		HTS_CHECK_MSG(R.MaxBrakeTemp < 260.0, "the drums pass the GSRS limit: " + HtsTest::Show(R.MaxBrakeTemp) + " C");
		HTS_CHECK(R.MinBrakeEff > 0.99);
		HTS_CHECK(R.MaxSpeed < 12.0 * 1.25);
		for (const int K : { DriveMonitor::Jolt, DriveMonitor::Roll, DriveMonitor::Fall, DriveMonitor::OffRoad })
			HTS_CHECK_MSG(R.Mon.K[K].Count == 0, std::string(DriveMonitor::Name(K)) + " on the descent away from the undrivable bends, worst at s " + HtsTest::Show(R.Mon.K[K].AtS));
	}
}
