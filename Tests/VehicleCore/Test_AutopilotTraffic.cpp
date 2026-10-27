// The route autopilot in traffic. The hill-traffic film of 2026-10-27 (take 3: claude_temp/logs/hill_hairpin3_traffic.log, night_shots/qa3_hill3_traffic_closeup 11-12): a coach stood 24 s in plain
// view above a hairpin and the autopilot drove the truck into it at 4.9 m/s without braking (WRECK t 42.87 at 1253.5 / 3844.9), and at the hairpin's exit the truck cut the inside by 2 m and swept the
// oncoming lane with its nose, yawed 22-25 deg across the road. The routes of the game are the road's centre line: the truck keeps its lane 1.75 m to the left of it (India keeps left; half of a
// 3.5 m lane). The obstacle is a coach of 12 x 2.5 m (the hill bus of the traffic); the truck is the game's Yak 6x4 with its own footprint, 9.6 x 2.5 m (the take-3 box: 9.3 x 2.9 m).
#include <limits>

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

	std::vector<std::vector<float>*> Columns(Lane& L) { return { &L.X, &L.Y, &L.Z, &L.EL, &L.ER, &L.VL, &L.VR, &L.BL, &L.BR, &L.DL, &L.DR, &L.Curv, &L.Grade }; }

	/** The hero road the other way (Nainital -> Kathgodam), as Hero_Route_Descent_Brakes_Stay_Cool drives it. */
	Lane Reversed(Lane L)
	{
		for (std::vector<float>* C : Columns(L)) std::reverse(C->begin(), C->end());
		std::swap(L.EL, L.ER); std::swap(L.VL, L.VR); std::swap(L.BL, L.BR); std::swap(L.DL, L.DR);
		for (float& C : L.Curv) C = -C;
		for (float& Gr : L.Grade) Gr = -Gr;
		return L;
	}

	/** The stations of L between arc lengths S0 and S1. */
	Lane Slice(const Lane& L, double S0, double S1)
	{
		Lane Src = L, Out = L;
		const std::vector<std::vector<float>*> From = Columns(Src), To = Columns(Out);
		for (std::vector<float>* C : To) C->clear();
		double S = 0.0;
		for (size_t I = 0; I < L.N(); ++I)
		{
			if (I) S += std::hypot(double(L.X[I] - L.X[I - 1]), double(L.Y[I] - L.Y[I - 1]));
			if (S < S0 || S > S1) continue;
			for (size_t K = 0; K < From.size(); ++K) To[K]->push_back((*From[K])[I]);
		}
		return Out;
	}

	/** A lane of the road (Offset to the left of the route line; -1.75: the oncoming lane), as the autopilot builds it: its point at the route's station s is At(s). */
	Route LaneOf(const Lane& L, double Offset)
	{
		std::vector<V2> Pts;
		for (size_t I = 0; I < L.N(); ++I) Pts.push_back(V2{ L.X[I], L.Y[I] });
		AutopilotParams AP;
		AP.LaneOffsetM = Offset;
		Route Rt;
		Rt.Build(Pts, {}, AP);
		return Rt;
	}

	/** A coach of 12 x 2.5 m standing with its centre at the route's station S in the lane Offset to the left of the route line, along the lane or against it. */
	AutopilotObstacle Coach(const Lane& L, double Offset, double S, bool bFacingUs = false)
	{
		const Route Rt = LaneOf(L, Offset);
		const V2 P = Rt.At(S), A = Rt.At(S - 2.0), B = Rt.At(S + 2.0);
		const double Hl = std::max(std::hypot(B.X - A.X, B.Y - A.Y), 1e-9);
		AutopilotObstacle O;
		O.Centre = P;
		O.Forward = V2{ (B.X - A.X) / Hl * (bFacingUs ? -1.0 : 1.0), (B.Y - A.Y) / Hl * (bFacingUs ? -1.0 : 1.0) };
		O.HalfLen = 6.0; O.HalfWidth = 1.25;
		return O;
	}

	void PrintTraffic(const char* Name, const DriveResult& R)
	{
		std::printf("    %-34s %s in %5.1f s, closest to the coach %5.2f m%s, stopped %s, crept %.2f m held; nose into the oncoming lane %.2f m (s %.0f), any corner %.2f m (s %.0f), past the road's edge %.2f m;",
			Name, R.bFinished ? "done" : "NOT FINISHED", R.Seconds, R.MinObstacleGap, R.bObstacleContact ? " CONTACT" : "", R.bStoppedForObstacle ? "yes" : "no", R.HeldCreep,
			R.MaxNoseOncoming, R.NoseOncomingS, R.MaxBodyOncoming, R.BodyOncomingS, R.MaxPastEdge);
		for (int K = 0; K < DriveMonitor::KindCount; ++K) if (R.Mon.K[K].Count) std::printf(" %s %d (worst %.1f at s %.0f)", DriveMonitor::Name(K), R.Mon.K[K].Count, R.Mon.K[K].Worst, R.Mon.K[K].AtS);
		std::printf("\n");
	}

	void CheckClean(const DriveResult& R)
	{
		for (const int K : { DriveMonitor::Jolt, DriveMonitor::Roll, DriveMonitor::Fall, DriveMonitor::OffRoad, DriveMonitor::Runaway, DriveMonitor::Stuck })
			HTS_CHECK_MSG(R.Mon.K[K].Count == 0, std::string(DriveMonitor::Name(K)) + " at s " + HtsTest::Show(R.Mon.K[K].AtS));
	}
}

// the take-3 case on the real road: a coach stands in the truck's lane with its rear 30 m ahead of the truck's nose; the truck comes at it at about 8 m/s (or pulls away towards it) on the climb and on
// the descent of the hero road, empty and laden. It must come to rest at least 2 m short of it (a driver's gap at a standing queue), hold there without creeping while the coach stands (30 s), and drive
// on when the coach has gone. The stretches (110 m each) stay clear of the junction connectors (s 687-718 and 779-801 of the way up) and of the 8.5 m bend (s 946-958)
HTS_TEST(Autopilot_Stops_For_A_Coach_Standing_In_Its_Lane_Hero_Route)
{
	std::vector<Lane> Lanes;
	HTS_REQUIRE(ReadLanes(HeroFile(), Lanes) && Lanes.size() == 1);
	const Lane Up = Lanes[0], Down = Reversed(Lanes[0]);
	struct Case { bool bDown; double S0; };
	for (const Case& C : { Case{ false, 100.0 }, Case{ false, 300.0 }, Case{ false, 900.0 }, Case{ true, 150.0 }, Case{ true, 900.0 } })
		for (const double Cargo : { 0.0, YakCargoT })
			for (const double V0 : { 8.0, 0.0 })
			{
				const Lane L = Slice(C.bDown ? Down : Up, C.S0, C.S0 + 110.0);
				RibbonTerrain T(L);
				DriveOptions O;
				O.CargoT = Cargo;
				O.RouteSpeed = 12.0;
				O.StartSpeed = V0;
				O.MaxSeconds = 120.0;
				O.LaneOffset = 1.75;
				O.Obstacles = { Coach(L, 1.75, O.FootFront + 30.0 + 6.0) };
				O.ObstacleUntil = 30.0;
				const DriveResult R = DriveRoute(T, L, O);
				char Name[96];
				std::snprintf(Name, sizeof(Name), "%s s %.0f, %s, from %.0f m/s", C.bDown ? "down" : "up", C.S0, Cargo > 0.0 ? "laden" : "empty", V0);
				PrintTraffic(Name, R);
				HTS_CHECK_MSG(!R.bObstacleContact, std::string("hit the coach: ") + Name);
				HTS_CHECK_MSG(R.MinObstacleGap >= 2.0, std::string("closer than 2 m to the coach: ") + HtsTest::Show(R.MinObstacleGap) + " m, " + Name);
				HTS_CHECK_MSG(R.bStoppedForObstacle, std::string("did not stop for the coach: ") + Name);
				HTS_CHECK_MSG(R.HeldCreep < 0.3, std::string("crept towards the coach while held: ") + HtsTest::Show(R.HeldCreep) + " m, " + Name);
				HTS_CHECK_MSG(R.bFinished, std::string("did not drive on when the coach had gone: ") + Name);
				CheckClean(R);
			}
}

// the take-3 place: a hairpin climbing at 12 %, and the coach standing in the truck's lane just past its exit (out of sight until the truck is round). The truck sees it along its own path, round the bend
HTS_TEST(Autopilot_Stops_For_A_Coach_Past_A_Hairpin_Exit)
{
	for (const double Turn : { 180.0, -180.0 })
		for (const double Cargo : { 0.0, YakCargoT })
		{
			Lane L = MakeLane(ArcPts(40.0, 16.0, Turn, 80.0), [](double S) { return 0.12 * S; }, 1, 5.1);
			L.SpeedKmh = 40.f;
			RibbonTerrain T(L);
			const double ArcEnd = 40.0 + 16.0 * Pi;
			DriveOptions O;
			O.CargoT = Cargo;
			O.RouteSpeed = 12.0;
			O.MaxSeconds = 150.0;
			O.LaneOffset = 1.75;
			O.Obstacles = { Coach(L, 1.75, ArcEnd + 14.0) };     // the lane's s runs a little short of the route's round a bend: the coach's rear is a few metres past the exit
			O.ObstacleUntil = 60.0;
			const DriveResult R = DriveRoute(T, L, O);
			char Name[96];
			std::snprintf(Name, sizeof(Name), "%s hairpin r 16, %s", Turn > 0.0 ? "right" : "left", Cargo > 0.0 ? "laden" : "empty");
			PrintTraffic(Name, R);
			HTS_CHECK_MSG(!R.bObstacleContact, std::string("hit the coach: ") + Name);
			HTS_CHECK_MSG(R.MinObstacleGap >= 2.0, std::string("closer than 2 m to the coach: ") + HtsTest::Show(R.MinObstacleGap) + " m, " + Name);
			HTS_CHECK_MSG(R.bStoppedForObstacle, std::string("did not stop for the coach: ") + Name);
			HTS_CHECK(R.bFinished);
			CheckClean(R);
		}
}

// a coach waiting in the oncoming lane at the hairpin's exit (the other side of the road, its own lane): the truck keeps its lane and passes it without touching it
HTS_TEST(Autopilot_Passes_A_Coach_Waiting_In_The_Oncoming_Lane_At_A_Hairpin)
{
	for (const double Turn : { 180.0, -180.0 })
	{
		Lane L = MakeLane(ArcPts(40.0, 16.0, Turn, 80.0), [](double S) { return 0.12 * S; }, 1, 5.1);
		L.SpeedKmh = 40.f;
		RibbonTerrain T(L);
		const double ArcEnd = 40.0 + 16.0 * Pi;
		DriveOptions O;
		O.RouteSpeed = 12.0;
		O.MaxSeconds = 150.0;
		O.LaneOffset = 1.75;
		O.Obstacles = { Coach(L, -1.75, ArcEnd + 10.0, true) };
		O.ObstacleUntil = 60.0;
		const DriveResult R = DriveRoute(T, L, O);
		char Name[96];
		std::snprintf(Name, sizeof(Name), "%s hairpin r 16, coach oncoming", Turn > 0.0 ? "right" : "left");
		PrintTraffic(Name, R);
		HTS_CHECK_MSG(!R.bObstacleContact, std::string("hit the coach: ") + Name);
		HTS_CHECK_MSG(R.MinObstacleGap >= 0.3, std::string("brushed past the coach: ") + HtsTest::Show(R.MinObstacleGap) + " m, " + Name);
		HTS_CHECK(R.bFinished);
		CheckClean(R);
	}
}

// hairpins the truck can drive in its lane (radius of the road's centre line 16 and 22 m; the Yak's front axle turns on 11.1 m at full lock, so the inside lane of a 16 m hairpin, 14.25 m, leaves it
// room): through the bend and out of it the nose stays out of the oncoming lane (0.3 m: a tyre's width on the line) and the truck stays on the road, climbing and descending, empty and laden
HTS_TEST(Autopilot_Hairpin_Exit_Keeps_The_Nose_In_Its_Lane)
{
	for (const double Radius : { 16.0, 22.0 })
		for (const double Turn : { 180.0, -180.0 })
			for (const double Grade : { 0.12, -0.12 })
				for (const double Cargo : { 0.0, YakCargoT })
				{
					Lane L = MakeLane(ArcPts(40.0, Radius, Turn, 60.0), [Grade](double S) { return Grade * S; }, 1, 5.1);
					L.SpeedKmh = 40.f;
					RibbonTerrain T(L);
					DriveOptions O;
					O.CargoT = Cargo;
					O.RouteSpeed = 12.0;
					O.MaxSeconds = 150.0;
					O.LaneOffset = 1.75;
					const DriveResult R = DriveRoute(T, L, O);
					char Name[96];
					std::snprintf(Name, sizeof(Name), "%s r %.0f, %s %.0f %%, %s", Turn > 0.0 ? "right" : "left", Radius, Grade > 0.0 ? "up" : "down", std::fabs(Grade) * 100.0, Cargo > 0.0 ? "laden" : "empty");
					PrintTraffic(Name, R);
					HTS_CHECK(R.bFinished);
					HTS_CHECK_MSG(R.MaxNoseOncoming <= 0.3, std::string("the nose in the oncoming lane: ") + HtsTest::Show(R.MaxNoseOncoming) + " m at s " + HtsTest::Show(R.NoseOncomingS) + ", " + Name);
					HTS_CHECK_MSG(R.MaxPastEdge <= 0.3, std::string("past the road's edge: ") + HtsTest::Show(R.MaxPastEdge) + " m, " + Name);
					CheckClean(R);
				}
}

// the whole hero road in the truck's lane, up and down: the nose out of the oncoming lane and the truck on the road everywhere outside the undrivable junction connectors, and the drive as clean as
// on the centre line. The two connectors that double back (s 687-718 and 779-801 of the way up, Hero_Route_Geometry: 2.5 m bends and sideways steps) are left out from 15 m before them (the truck's
// lane is the route smoothed over about 18 m) to 30-40 m after them, where a truck that ran wide finds the road again. Left out of the lane measures only: one real bend the truck cannot drive in
// its lane, s 946-958 of the way up, 98 deg of a 8.5 m radius to the right (up the hill the truck's lane is its outside and it stays in it; down the hill its inside, 6.75 m, where the Yak's front
// axle turns on 11.1 m at full lock: a driver takes the whole road), the junction pad of s 1000-1020 (15-19 m to each side of the route: no lanes there), and up the hill the start: a
// splice of two road pieces 11 m from it steps the route 5.25 m sideways (down the hill, the same splice 11 m before the end)
HTS_TEST(Autopilot_Hero_Route_Keeps_Its_Lane)
{
	std::vector<Lane> Lanes;
	HTS_REQUIRE(ReadLanes(HeroFile(), Lanes) && Lanes.size() == 1);
	for (const bool bDown : { false, true })
	{
		const Lane L = bDown ? Reversed(Lanes[0]) : Lanes[0];
		const double Len = L.Length();
		RibbonTerrain T(L);
		DriveOptions O;
		O.RouteSpeed = 12.0;
		O.MaxSeconds = 400.0;
		O.LaneOffset = 1.75;
		using Zones = std::vector<std::pair<double, double>>;
		O.ExcusedS = bDown ? Zones{ { Len - 801.0 - 15.0, Len - 779.0 + 30.0 }, { Len - 718.0 - 15.0, Len - 687.0 + 39.0 } } : Zones{ { 672.0, 748.0 }, { 764.0, 831.0 } };
		O.LaneExcusedS = bDown ? Zones{ { Len - 958.0 - 10.0, Len - 946.0 + 20.0 }, { Len - 1020.0 - 15.0, Len - 1000.0 + 30.0 }, { Len - 30.0, Len } } : Zones{ { 0.0, 30.0 }, { 985.0, 1050.0 } };
		const DriveResult R = DriveRoute(T, L, O);
		PrintTraffic(bDown ? "hero road down, empty" : "hero road up, empty", R);
		HTS_CHECK(R.bFinished);
		// the nose out of the oncoming lane to 0.6 m: the worst (0.53 m, s 671 down the hill) is the exit of a bend to the left 10 m before a splice that steps the route 1.8 m sideways,
		// where the road's centre line is known to half the step, and the line may move in only 0.4 m for the pursuit's front axle (AutopilotParams::RoadHalfWidthM 3.6: the road is 5.1 there)
		HTS_CHECK_MSG(R.MaxNoseOncoming <= 0.6, "the nose in the oncoming lane: " + HtsTest::Show(R.MaxNoseOncoming) + " m at s " + HtsTest::Show(R.NoseOncomingS));
		// the inside tyres of a tight left-hand bend may run onto the verge by a tyre's width: the take-3 hairpin (s 161-168 up, 10 m to the left; the truck's rear left corner 0.30 m over its
		// edge at 2.7 m/s while the nose stays out of the oncoming lane) and a junction pad where the road widens (s 258 down)
		HTS_CHECK_MSG(R.MaxPastEdge <= 0.5, "past the road's edge: " + HtsTest::Show(R.MaxPastEdge) + " m at s " + HtsTest::Show(R.PastEdgeS));
		CheckClean(R);
	}
}

// ---- the parts on their own, and attempts to break them

HTS_TEST(Autopilot_RectsOverlap_Separating_Axes)
{
	const V2 X{ 1.0, 0.0 }, D45{ std::sqrt(0.5), std::sqrt(0.5) };
	HTS_CHECK(RectsOverlap(V2{ 0, 0 }, X, 2.0, 1.0, V2{ 3.9, 0 }, X, 2.0, 1.0));                 // nose to tail, 0.1 m into each other
	HTS_CHECK(!RectsOverlap(V2{ 0, 0 }, X, 2.0, 1.0, V2{ 4.1, 0 }, X, 2.0, 1.0));                // 0.1 m apart
	HTS_CHECK(!RectsOverlap(V2{ 0, 0 }, X, 2.0, 1.0, V2{ 0, 2.05 }, X, 2.0, 1.0));               // side by side
	// a box turned 45 deg off the corner of another: the corners' diagonal decides, not the bounding squares (those overlap)
	HTS_CHECK(!RectsOverlap(V2{ 0, 0 }, X, 1.0, 1.0, V2{ 2.5, 2.5 }, D45, 1.0, 1.0));
	HTS_CHECK(!RectsOverlap(V2{ 0, 0 }, X, 1.0, 1.0, V2{ 2.0, 2.0 }, D45, 1.0, 1.0));             // its near edge x + y = 2.59 passes the corner (1, 1)
	HTS_CHECK(RectsOverlap(V2{ 0, 0 }, X, 1.0, 1.0, V2{ 1.5, 1.5 }, D45, 1.0, 1.0));              // x + y = 1.59 cuts it
}

HTS_TEST(Autopilot_OffsetLeft_Keeps_Left_And_Every_Point)
{
	// heading +x: its left is -y (the right of a heading (x, y) is (-y, x))
	const std::vector<V2> Line = StraightPts(20.0);
	const std::vector<V2> L = OffsetLeft(Line, 1.75);
	HTS_REQUIRE(L.size() == Line.size());
	for (size_t I = 0; I < L.size(); ++I) { HTS_CHECK_NEAR(L[I].Y, -1.75, 1e-9); HTS_CHECK_NEAR(L[I].X, Line[I].X, 1e-9); }
	// break it: a route that doubles back (a 1.8 m stub out and back, as the route builder makes at a junction), repeated points, two points only
	std::vector<V2> Bad = { { 0, 0 }, { 2.5, 0 }, { 2.5, 0 }, { 5, 0 }, { 5, 1.8 }, { 5, 0 }, { 7.5, 0 }, { 10, 0 } };
	for (const std::vector<V2>& P : { Bad, std::vector<V2>{ { 0, 0 }, { 1, 0 } }, std::vector<V2>{ { 3, 3 }, { 3, 3 }, { 3, 3 } } })
	{
		const std::vector<V2> O = OffsetLeft(P, 1.75);
		HTS_CHECK(O.size() == P.size());
		for (const V2& Q : O) HTS_CHECK(std::isfinite(Q.X) && std::isfinite(Q.Y));
	}
}

// the speed plan reads a bend at its real curvature: a 16 m bend at LatAccel 2.2 m/s2 is 5.9 m/s (the old divisor planned 8.0 m/s: 4.4 m/s2 sideways); in the truck's lane the left-hand bend is
// tighter (14.25 m: 5.6 m/s), the right-hand one wider (17.75 m and the swing: at least 6.2 m/s)
HTS_TEST(Autopilot_Plan_Reads_The_Bend_Of_Its_Lane)
{
	for (const double Off : { 0.0, 1.75 })
		for (const double Turn : { 180.0, -180.0 })
		{
			const std::vector<V2> Pts = ArcPts(40.0, 16.0, Turn, 60.0);
			AutopilotParams AP;
			AP.RouteSpeed = 12.0; AP.LaneOffsetM = Off;
			Autopilot Pilot;
			Pilot.Start(Pts, std::vector<double>(Pts.size(), 12.0), AP);
			const double Mid = Pilot.R.SpeedAt(40.0 + 8.0 * Pi);                  // the middle of the arc
			// the left lane of the left-hand bend: 14.25 m, moved in for the pursuit's front axle by (5.645^2 - 2.256^2) / (2 x 14.25) = 0.94 m, capped at the 0.4 m a 3.6 m road leaves (Route::Build)
			const double Hug = std::min((AP.Wheelbase * AP.Wheelbase - std::pow(AP.Wheelbase - AP.FrontAxleM, 2.0)) / (2.0 * 14.25), AP.RoadHalfWidthM - AP.LaneOffsetM - AP.HalfWidthM - 0.2);
			const double Expect = Off == 0.0 ? std::sqrt(2.2 * 16.0) : (Turn < 0.0 ? std::sqrt(2.2 * (14.25 - Hug)) : std::sqrt(2.2 * 17.75));
			std::printf("    offset %.2f %s: %.2f m/s in the bend (%.2f from the radius alone)\n", Off, Turn > 0.0 ? "right" : "left", Mid, Expect);
			if (Off > 0.0 && Turn > 0.0) HTS_CHECK(Mid >= Expect * 0.93 && Mid < 7.0);           // the swing widens it a little; the plan reads about 5 % under the bare radius (smoothed, the worst of +- 5 m)
			else HTS_CHECK_NEAR(Mid, Expect, 0.08 * Expect);
		}
}

// bad data from the traffic must not stop or crash the truck: a box with no position, no velocity, no size; and what is behind the truck (a car that ran into its tail) is not in its way
HTS_TEST(Autopilot_Obstacles_Bad_Data_And_Behind)
{
	const std::vector<V2> Pts = StraightPts(200.0);
	Autopilot Pilot;
	Pilot.Start(Pts, std::vector<double>(Pts.size(), 12.0), AutopilotParams());
	const double Nan = std::numeric_limits<double>::quiet_NaN(), Inf = std::numeric_limits<double>::infinity();
	AutopilotObstacle NoPos; NoPos.Centre = V2{ Nan, 0.0 };
	AutopilotObstacle NoVel; NoVel.Centre = V2{ 30.0, 0.0 }; NoVel.Velocity = V2{ Inf, 0.0 };
	AutopilotObstacle Tail; Tail.Centre = V2{ -6.5, 0.0 }; Tail.HalfLen = 2.0;                       // touching the truck's tail (4.9 m behind its origin)
	AutopilotObstacle Point; Point.Centre = V2{ 25.0, 0.0 }; Point.HalfLen = 0.0; Point.HalfWidth = 0.0;
	Pilot.SetObstacles({ NoPos, NoVel, Tail });
	DriverInput In = Pilot.Update(0.0, 0.0, 1.0, 0.0, 5.0, 1.0 / 60.0);
	HTS_CHECK(Pilot.ObstacleGap > 1e8);
	HTS_CHECK(In.Throttle > 0.0 && In.Brake == 0.0);
	// a point (a box of no size) in the lane still counts
	Pilot.SetObstacles({ Point });
	In = Pilot.Update(0.0, 0.0, 1.0, 0.0, 5.0, 1.0 / 60.0);
	HTS_CHECK(Pilot.ObstacleGap > 15.0 && Pilot.ObstacleGap < 25.0);
	// something already touching the nose: hold, do not push into it
	AutopilotObstacle Nose; Nose.Centre = V2{ 6.5, 0.0 };
	Pilot.SetObstacles({ Nose });
	In = Pilot.Update(0.0, 0.0, 1.0, 0.0, 0.0, 1.0 / 60.0);
	HTS_CHECK_EQ(Pilot.ObstacleGap, 0.0);
	HTS_CHECK(In.Throttle == 0.0 && In.Brake >= 0.5);
}

// a car cuts in 8 m ahead of the truck at 8 m/s (no stop is possible in that room): the full pedal on the very update it is seen, no throttle
HTS_TEST(Autopilot_Cut_In_Gets_The_Full_Pedal_At_Once)
{
	const std::vector<V2> Pts = StraightPts(200.0);
	Autopilot Pilot;
	Pilot.Start(Pts, std::vector<double>(Pts.size(), 12.0), AutopilotParams());
	Pilot.Update(0.0, 0.0, 1.0, 0.0, 8.0, 1.0 / 60.0);
	AutopilotObstacle Car; Car.Centre = V2{ 4.7 + 8.0 + 2.0, 0.0 }; Car.HalfLen = 2.0; Car.HalfWidth = 0.9;
	Pilot.SetObstacles({ Car });
	const DriverInput In = Pilot.Update(0.1, 0.0, 1.0, 0.0, 8.0, 1.0 / 60.0);
	HTS_CHECK_EQ(In.Brake, 1.0);
	HTS_CHECK_EQ(In.Throttle, 0.0);
}

// moving traffic on a straight 12 % climb (the harness moves an obstacle on a straight line): a slow lorry ahead in the lane (3 m/s), and a car coming down in the truck's lane head-on
// (overtaking: 6 m/s towards it) that pulls up after 24 m and waits there. The truck follows the lorry without touching it and without stopping dead behind it (a second of its speed more than
// the standing gap); for the oncoming car, seen where it will be, it stops at least 2 m short, and drives on when the car has gone
HTS_TEST(Autopilot_Moving_Traffic_Follow_And_Head_On)
{
	Lane L = MakeLane(StraightPts(160.0), [](double S) { return 0.12 * S; }, 1, 5.1);
	L.SpeedKmh = 40.f;
	RibbonTerrain T(L);
	const Route Rt = LaneOf(L, 1.75);
	{
		DriveOptions O;
		O.RouteSpeed = 12.0; O.MaxSeconds = 80.0; O.LaneOffset = 1.75; O.StartSpeed = 6.0;
		AutopilotObstacle Lorry = Coach(L, 1.75, 4.7 + 20.0 + 4.0);
		Lorry.HalfLen = 4.0;
		// the lorry drives up the lane at 3 m/s for 60 m, then turns off
		const V2 A = Rt.At(28.7), B = Rt.At(88.7);
		const double Len = std::hypot(B.X - A.X, B.Y - A.Y);
		Lorry.Velocity = V2{ (B.X - A.X) / Len * 3.0, (B.Y - A.Y) / Len * 3.0 };
		O.Obstacles = { Lorry };
		O.ObstacleUntil = 60.0 / 3.0;
		const DriveResult R = DriveRoute(T, L, O);
		PrintTraffic("lorry ahead at 3 m/s", R);
		HTS_CHECK(!R.bObstacleContact);
		HTS_CHECK(R.MinObstacleGap >= 2.0);
		HTS_CHECK(R.bFinished);
		CheckClean(R);
	}
	{
		DriveOptions O;
		O.RouteSpeed = 12.0; O.MaxSeconds = 80.0; O.LaneOffset = 1.75; O.StartSpeed = 6.0;
		AutopilotObstacle Car = Coach(L, 1.75, 4.7 + 60.0 + 2.0, true);
		Car.HalfLen = 2.0; Car.HalfWidth = 0.9;
		Car.Velocity = V2{ Car.Forward.X * 6.0, Car.Forward.Y * 6.0 };
		O.Obstacles = { Car };
		O.ObstacleStopAfter = 4.0;                               // it pulls up after 24 m and waits in the truck's lane, then leaves
		O.ObstacleUntil = 30.0;
		const DriveResult R = DriveRoute(T, L, O);
		PrintTraffic("car head-on at 6 m/s", R);
		HTS_CHECK(!R.bObstacleContact);
		HTS_CHECK(R.MinObstacleGap >= 2.0);
		HTS_CHECK(R.bStoppedForObstacle);
		HTS_CHECK(R.bFinished);
		CheckClean(R);
	}
}

// the take-5 film of the hill-traffic session (claude_temp/logs/hill_hairpin5_*, 2026-10-27): an SUV stands above the switchback of road 1004 (hero s 150-170), in its own lane at the road's edge
// (road s 5.0, d -2.85: 1254.2 / 3844.9), waiting for the truck to come round; the truck came out of the bend at d +0.89 (its lane line is +1.75), its footprint 4.3 m wide across the road, yawed
// about 20 deg, and hit it at 5.2 m/s with no braking. The film's route was the hero road moved 1.0 m to the left (made for the old autopilot, which drove the centre line). On the centre line the
// truck must come out at +1.2 or more with its footprint at most 4 m across the road (the hill-traffic session's pass line) and pass the SUV without stopping for it (it is waiting for the truck);
// on the film's route as well it must not touch it
HTS_TEST(Autopilot_Take5_Switchback_Exit_Passes_The_Waiting_Suv)
{
	std::vector<Lane> Lanes;
	HTS_REQUIRE(ReadLanes(HeroFile(), Lanes) && Lanes.size() == 1);
	const Lane L = Slice(Lanes[0], 60.0, 230.0);
	const V2 SuvAt{ 1254.2, 3844.9 };
	// the SUV's place on the route: the nearest station, the road's direction there (the SUV faces down it, towards the truck)
	double Best = 1e12, SSuv = 0.0, S = 0.0;
	V2 H{ 1.0, 0.0 };
	for (size_t I = 1; I < L.N(); ++I)
	{
		S += std::hypot(double(L.X[I] - L.X[I - 1]), double(L.Y[I] - L.Y[I - 1]));
		const double D = std::hypot(L.X[I] - SuvAt.X, L.Y[I] - SuvAt.Y);
		if (D < Best)
		{
			Best = D; SSuv = S;
			const double Hl = std::hypot(double(L.X[I] - L.X[I - 1]), double(L.Y[I] - L.Y[I - 1]));
			H = V2{ (L.X[I] - L.X[I - 1]) / Hl, (L.Y[I] - L.Y[I - 1]) / Hl };
		}
	}
	std::printf("    the SUV at s %.1f of the stretch, %.1f m from the route line\n", SSuv, Best);
	// take 6 (claude_temp/logs/hill_hairpin6_*, on 1ee72088b): the SUV stood 0.55 m nearer the centre line (road s 5.1, d -2.3) and the truck held for it at road s 15, inside the switchback, its
	// nose yawed across the centre line: the swept path drawn straight on along that heading ran into the other lane, where the real path curves away (it passed with about a metre of air)
	for (const int Take : { 5, 6 })
		for (const double Shift : { 0.0, 1.0 })
			for (const double Cargo : { 0.0, YakCargoT })
		{
			if (Take == 6 && Shift > 0.0) continue;
			AutopilotObstacle Suv;
			Suv.Centre = Take == 5 ? SuvAt : V2{ SuvAt.X + H.Y * 0.55, SuvAt.Y - H.X * 0.55 };     // 0.55 m to the truck's left of the take-5 place (the left of heading (x, y) is (y, -x))
			Suv.Forward = V2{ -H.X, -H.Y }; Suv.HalfLen = 2.3; Suv.HalfWidth = 0.95;
			DriveOptions O;
			O.CargoT = Cargo;
			O.RouteSpeed = 5.5;                                         // the film's route speed
			O.MaxSeconds = 150.0;
			O.LaneOffset = 1.75;
			O.RouteShift = Shift;
			O.Obstacles = { Suv };
			O.LineWindowS = { SSuv - 8.0, SSuv + 1.0 };                 // road s 12 -> 5 of the film
			RibbonTerrain T(L);
			const DriveResult R = DriveRoute(T, L, O);
			char Name[96];
			std::snprintf(Name, sizeof(Name), "take %d, %s route, %s", Take, Shift > 0.0 ? "film's shifted" : "centre-line", Cargo > 0.0 ? "laden" : "empty");
			PrintTraffic(Name, R);
			std::printf("      at the exit: the truck's centre %+.2f .. %+.2f m (lane line +1.75), its footprint %.1f m across the road, its right-most corner %+.2f m\n", R.MinCentreLat, R.MaxCentreLat,
				R.MaxBoxWidth, R.MinBodyLat);
			HTS_CHECK_MSG(!R.bObstacleContact, std::string("hit the SUV: ") + Name);
			HTS_CHECK(R.bFinished);
			if (Shift == 0.0)
			{
				// in its lane at the exit: the centre at +1.2 or more (the hill-traffic session's line), none of the body over the centre line, nothing past the road's edge (the switchback is
				// 5.1 m to each side in the road data; a yawed 9.6 m truck is 4 m across the road there and comes out on the inside, +2.2 .. +2.7); the SUV passed with room and not waited for
				HTS_CHECK_MSG(R.MinCentreLat >= 1.2, std::string("out of its lane at the exit: ") + HtsTest::Show(R.MinCentreLat) + " m, " + Name);
				HTS_CHECK_MSG(R.MaxPastEdge <= 0.3, std::string("over the road's edge: ") + HtsTest::Show(R.MaxPastEdge) + " m, " + Name);
				HTS_CHECK_MSG(R.MinBodyLat >= 0.0, std::string("a corner over the centre line at the exit: ") + HtsTest::Show(R.MinBodyLat) + " m, " + Name);
				// take 6's SUV stood 0.55 m nearer: the truck crawls past it at about a metre (the film: "about a metre of air"), more than the 0.4 m the traffic check keeps
				HTS_CHECK_MSG(R.MinObstacleGap >= (Take == 5 ? 1.0 : 0.8), std::string("brushed the SUV: ") + HtsTest::Show(R.MinObstacleGap) + " m, " + Name);
				HTS_CHECK_MSG(!R.bStoppedForObstacle, std::string("stopped for the SUV that waits for it: ") + Name);
				CheckClean(R);
			}
		}
}

// traffic keeps its lane: an SUV coming down in its own lane 40 m ahead at 9 m/s, its nose 8 deg towards the truck's lane (out of a bend), is not drawn straight across into the truck's path for
// 4 s (take 5: the truck stopped for a car that passed with 3.8 m of air); a car crossing the truck's path is still seen (its sideways motion is drawn for 1 s)
HTS_TEST(Autopilot_Prediction_Keeps_Traffic_In_Its_Lane)
{
	const std::vector<V2> Pts = StraightPts(200.0);
	AutopilotParams AP;
	AP.LaneOffsetM = 1.75;                                                    // the truck's lane at y -1.75, the other lane at +1.75
	Autopilot Pilot;
	Pilot.Start(Pts, std::vector<double>(Pts.size(), 12.0), AP);
	const double A8 = Deg2Rad(8.0);
	AutopilotObstacle Suv;
	Suv.Centre = V2{ 40.0, 2.85 }; Suv.Forward = V2{ -std::cos(A8), -std::sin(A8) }; Suv.HalfLen = 2.3; Suv.HalfWidth = 0.95;
	Suv.Velocity = V2{ Suv.Forward.X * 9.0, Suv.Forward.Y * 9.0 };
	Pilot.SetObstacles({ Suv });
	Pilot.Update(0.0, -1.75, 1.0, 0.0, 5.5, 1.0 / 60.0);
	HTS_CHECK_MSG(Pilot.ObstacleGap > 1e8, "stopped for an SUV in its own lane: gap " + HtsTest::Show(Pilot.ObstacleGap) + " m");
	AutopilotObstacle Crossing;
	Crossing.Centre = V2{ 16.0, 5.0 }; Crossing.Forward = V2{ 0.0, -1.0 }; Crossing.HalfLen = 2.0; Crossing.HalfWidth = 0.9; Crossing.Velocity = V2{ 0.0, -5.0 };
	Pilot.SetObstacles({ Crossing });
	Pilot.Update(0.0, -1.75, 1.0, 0.0, 5.5, 1.0 / 60.0);
	HTS_CHECK_MSG(Pilot.ObstacleGap < 1e8, "a car crossing its path not seen");
}

// the swept path starts from where the truck is: 0.9 m off its line towards the centre and yawed 20 deg to the right (the take-5 exit), the body will sweep an SUV standing at the far edge of the
// other lane 9.5 m ahead, which a path on the line passes 2 m clear: it is seen
HTS_TEST(Autopilot_Sweep_Starts_From_The_Trucks_Pose)
{
	const std::vector<V2> Pts = StraightPts(200.0);
	AutopilotParams AP;
	AP.LaneOffsetM = 1.75;
	Autopilot Pilot;
	Pilot.Start(Pts, std::vector<double>(Pts.size(), 12.0), AP);
	AutopilotObstacle Suv;
	Suv.Centre = V2{ 9.5, 2.85 }; Suv.Forward = V2{ -1.0, 0.0 }; Suv.HalfLen = 2.3; Suv.HalfWidth = 0.95;
	Pilot.SetObstacles({ Suv });
	Pilot.Update(0.0, -1.75, 1.0, 0.0, 5.0, 1.0 / 60.0);                   // on its line, straight: clear
	HTS_CHECK(Pilot.ObstacleGap > 1e8);
	const double A20 = Deg2Rad(20.0);
	Pilot.Update(0.0, -0.85, std::cos(A20), std::sin(A20), 5.0, 1.0 / 60.0);
	std::printf("    off the line and yawed: the SUV met after %.1f m\n", Pilot.ObstacleGap);
	HTS_CHECK_MSG(Pilot.ObstacleGap < 1e8, "the yawed body's sweep not seen");
}
