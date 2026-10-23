// The route builder (tools/RouteBuild.h): a driving route between two points of the road graph, for the editor drives (ue_drive_args.json "route") and the lane drive. Replaces the Python route builder in scratch.
// The graph here is abstract (roads as polylines between junction numbers); the tool converts the real road_graph.json to it.
#include "HtsTest.h"
#include "tools/RouteBuild.h"

using namespace RouteBuild;

namespace
{
	RoadLite Line(int Uid, int FromJ, int ToJ, double X0, double Y0, double X1, double Y1, int N = 11)
	{
		RoadLite R;
		R.Uid = Uid; R.FromJ = FromJ; R.ToJ = ToJ;
		for (int I = 0; I < N; ++I) { const double T = static_cast<double>(I) / (N - 1); R.X.push_back(X0 + (X1 - X0) * T); R.Y.push_back(Y0 + (Y1 - Y0) * T); }
		return R;
	}

	double Gap(const RouteResult& R)
	{
		double Max = 0.0;
		for (size_t I = 1; I < R.X.size(); ++I) Max = std::max(Max, std::hypot(R.X[I] - R.X[I - 1], R.Y[I] - R.Y[I - 1]));
		return Max;
	}
}

HTS_TEST(Route_Chain_Of_Two_Roads)
{
	const std::vector<RoadLite> Roads = { Line(1, 0, 1, 0, 0, 100, 0), Line(2, 1, 2, 100, 0, 100, 100) };
	const RouteResult R = BuildRoute(Roads, 20.0, 1.0, 100.0, 70.0);
	HTS_REQUIRE(R.bOk);
	HTS_CHECK_NEAR(R.X.front(), 20.0, 0.5);
	HTS_CHECK_NEAR(R.Y.front(), 0.0, 0.5);
	HTS_CHECK_NEAR(R.X.back(), 100.0, 0.5);
	HTS_CHECK_NEAR(R.Y.back(), 70.0, 0.5);
	HTS_CHECK_NEAR(R.Length, 80.0 + 70.0, 1.0);
	HTS_CHECK(Gap(R) < 11.0);
	HTS_CHECK_EQ(R.Uids.size(), static_cast<size_t>(2));
}

HTS_TEST(Route_Goes_Against_The_Road_Direction_Too)
{
	// the roads are two-way: the route from the far end to the near end runs the roads backwards
	const std::vector<RoadLite> Roads = { Line(1, 0, 1, 0, 0, 100, 0), Line(2, 1, 2, 100, 0, 100, 100) };
	const RouteResult R = BuildRoute(Roads, 100.0, 90.0, 10.0, 0.0);
	HTS_REQUIRE(R.bOk);
	HTS_CHECK_NEAR(R.Length, 90.0 + 90.0 + 10.0 - 10.0 + 0.0, 12.0);
	HTS_CHECK(Gap(R) < 11.0);
	HTS_CHECK(R.X.back() < 15.0);
}

HTS_TEST(Route_Takes_The_Shorter_Branch)
{
	//  0 --A--> 1 --B--> 2 (direct, 100 m)       and a detour 1 --C--> 3 --D--> 2 (about 200 m)
	const std::vector<RoadLite> Roads = { Line(1, 0, 1, 0, 0, 100, 0), Line(2, 1, 2, 100, 0, 200, 0), Line(3, 1, 3, 100, 0, 150, 100), Line(4, 3, 2, 150, 100, 200, 0) };
	const RouteResult R = BuildRoute(Roads, 10.0, 0.0, 190.0, 0.0);
	HTS_REQUIRE(R.bOk);
	HTS_CHECK_NEAR(R.Length, 180.0, 2.0);
	for (const int U : R.Uids) HTS_CHECK(U == 1 || U == 2);
}

HTS_TEST(Route_On_One_Road_Is_A_Piece_Of_It)
{
	const std::vector<RoadLite> Roads = { Line(1, 0, 1, 0, 0, 100, 0) };
	const RouteResult Fwd = BuildRoute(Roads, 20.0, 0.0, 70.0, 0.0);
	HTS_REQUIRE(Fwd.bOk);
	HTS_CHECK_NEAR(Fwd.Length, 50.0, 0.5);
	const RouteResult Back = BuildRoute(Roads, 70.0, 0.0, 20.0, 0.0);
	HTS_REQUIRE(Back.bOk);
	HTS_CHECK_NEAR(Back.Length, 50.0, 0.5);
	HTS_CHECK(Back.X.front() > Back.X.back());
}

HTS_TEST(Route_Cannot_Be_Broken_By_Odd_Input)
{
	// nothing to route on, a start far from every road, two islands, a loop road, start = end, NaN
	HTS_CHECK(!BuildRoute({}, 0, 0, 1, 1).bOk);
	const std::vector<RoadLite> Island = { Line(1, 0, 1, 0, 0, 100, 0), Line(2, 5, 6, 1000, 0, 1100, 0) };
	HTS_CHECK(!BuildRoute(Island, 10, 0, 1050, 0).bOk);                    // two islands: no route, and it says so
	HTS_CHECK(!BuildRoute(Island, 5000, 5000, 10, 0, 100.0).bOk);          // the start is 7 km from the nearest road, snap limit 100 m
	RoadLite Loop = Line(3, 4, 4, 0, 0, 10, 0);
	Loop.X = { 0, 50, 50, 0, 0 }; Loop.Y = { 0, 0, 50, 50, 0 };
	const RouteResult L = BuildRoute({ Loop }, 25.0, 0.0, 25.0, 50.0);
	HTS_CHECK(L.bOk);                                                      // a road that starts and ends at the same junction
	const std::vector<RoadLite> One = { Line(1, 0, 1, 0, 0, 100, 0) };
	const RouteResult Same = BuildRoute(One, 30.0, 0.0, 30.0, 0.0);
	HTS_CHECK(Same.bOk);
	HTS_CHECK(Same.Length < 1.0);
	HTS_CHECK(!BuildRoute(One, std::nan(""), 0.0, 10.0, 0.0).bOk);
	RoadLite Empty; Empty.Uid = 9; Empty.FromJ = 0; Empty.ToJ = 1;        // a road without stations
	HTS_CHECK(BuildRoute({ Empty, Line(1, 1, 2, 0, 0, 100, 0) }, 10.0, 0.0, 90.0, 0.0).bOk);
}

HTS_TEST(Route_Crosses_A_Junction_On_Its_Connector)
{
	// the roads stop at the edge of a junction 40 m apart (a hairpin pad): without the connector the route would jump over the gap in a straight line; with it the route follows the connector's curve
	RoadLite A = Line(1, 0, 1, 0, 0, 100, 0);
	RoadLite B = Line(2, 1, 2, 100, 40, 0, 40);                           // starts 40 m to the side of where A ends: a U-turn
	ConnLite C;
	C.FromUid = 1; C.FromEnd = 1; C.ToUid = 2; C.ToEnd = 0;
	for (int I = 0; I <= 16; ++I)                                         // a half circle of radius 20 m from (100, 0) to (100, 40)
	{
		const double T = 3.14159265358979 * static_cast<double>(I) / 16.0;
		C.X.push_back(100.0 + 20.0 * std::sin(T)); C.Y.push_back(20.0 - 20.0 * std::cos(T));
	}
	const RouteResult Without = BuildRoute({ A, B }, 10.0, 0.0, 10.0, 40.0);
	const RouteResult With = BuildRoute({ A, B }, 10.0, 0.0, 10.0, 40.0, 1e9, { C });
	HTS_REQUIRE(Without.bOk && With.bOk);
	HTS_CHECK(Gap(Without) > 30.0);                                       // the jump
	HTS_CHECK(Gap(With) < 11.0);                                          // the curve
	HTS_CHECK(With.Length > Without.Length + 10.0);                        // longer than the chord
	double MaxX = 0.0;
	for (const double X : With.X) MaxX = std::max(MaxX, X);
	HTS_CHECK(MaxX > 115.0);                                              // it swings out like the half circle
}

HTS_TEST(Route_Connector_Of_Another_Turn_Is_Not_Used)
{
	// a connector between other road ends must not be spliced into the route
	RoadLite A = Line(1, 0, 1, 0, 0, 100, 0), B = Line(2, 1, 2, 100, 40, 0, 40);
	ConnLite Wrong;
	Wrong.FromUid = 1; Wrong.FromEnd = 0; Wrong.ToUid = 2; Wrong.ToEnd = 1;
	for (int I = 0; I <= 8; ++I) { Wrong.X.push_back(300.0 + I); Wrong.Y.push_back(300.0); }
	const RouteResult R = BuildRoute({ A, B }, 10.0, 0.0, 10.0, 40.0, 1e9, { Wrong });
	HTS_REQUIRE(R.bOk);
	for (const double X : R.X) HTS_CHECK(X < 200.0);
}
