#include "HtsTest.h"

#include <array>
#include <cmath>
#include <limits>
#include <vector>

#include "TestSupport.h"
#include "UI/Core/HtsUiFlyPath.h"

using namespace HtsUi;

namespace
{
	using Pts = std::vector<std::array<double, 3>>;

	Pts Line(double Length, double Rise = 0.0, double Step = 25.0)
	{
		Pts P;
		for (double S = 0.0; S <= Length + 1e-9; S += Step) P.push_back({ 1000.0 + S, 2000.0, 50.0 + Rise * S / Length });
		return P;
	}

	double YawGap(double A, double B)
	{
		double D = std::fmod(A - B + 540.0, 360.0) - 180.0;
		return std::fabs(D);
	}
}

HTS_TEST(FlyPath_AStraightRoadIsFlownEastwardsAndTheLoopIsCurtained)
{
	FlyPath F;
	HTS_REQUIRE(F.Set(Line(600.0), 10.0, 8.0, 1.0));
	HTS_CHECK_NEAR(F.LengthM(), 600.0, 12.0);
	HTS_CHECK_NEAR(F.Duration(), F.LengthM() / 10.0, 1e-9);
	const FlyPose Start = F.At(0.0);
	HTS_CHECK_NEAR(Start.X, 1000.0, 1e-6);
	HTS_CHECK_NEAR(Start.Z, 58.0, 1e-6);                                       // 8 m above the road
	HTS_CHECK(YawGap(Start.YawDeg, 0.0) < 0.5);                                // +x is yaw 0
	HTS_CHECK(Start.PitchDeg < 0.0 && Start.PitchDeg > -20.0);                 // looks down the road, slightly down, never at the floor
	const FlyPose Mid = F.At(F.Duration() * 0.5);
	HTS_CHECK_NEAR(Mid.X, 1000.0 + F.LengthM() * 0.5, 2.0);
	HTS_CHECK_NEAR(Mid.Y, 2000.0, 1e-6);
	double Last = -1.0;
	for (double T = 0.0; T < F.Duration(); T += 0.5) { const double X = F.At(T).X; HTS_CHECK(X >= Last - 1e-9); Last = X; }   // always forwards
	// the curtain: black at both ends, clear in the middle, symmetrical
	HTS_CHECK_NEAR(F.Curtain(0.0), 1.0, 1e-9);
	HTS_CHECK(F.Curtain(F.Duration() - 1e-9) > 0.99);
	HTS_CHECK_NEAR(F.Curtain(F.Duration() * 0.5), 0.0, 1e-9);
	HTS_CHECK_NEAR(F.Curtain(0.3), F.Curtain(F.Duration() - 0.3), 1e-6);
	for (double T = 0.0; T < 1.0; T += 0.05) HTS_CHECK(F.Curtain(T + 0.05) <= F.Curtain(T) + 1e-9);   // opens, never flickers
}

HTS_TEST(FlyPath_TheTimeWrapsAndOddTimesAreTheStart)
{
	FlyPath F;
	HTS_REQUIRE(F.Set(Line(500.0)));
	const FlyPose A = F.At(7.0), B = F.At(7.0 + F.Duration() * 3.0);
	HTS_CHECK_NEAR(A.X, B.X, 1e-6);
	const double Nan = std::numeric_limits<double>::quiet_NaN(), Inf = std::numeric_limits<double>::infinity();
	for (const double T : { -5.0, Nan, -Inf, Inf })
	{
		const FlyPose P = F.At(T);
		HTS_CHECK_NEAR(P.X, F.At(0.0).X, 1e-6);
		HTS_CHECK(std::isfinite(P.Z) && std::isfinite(P.YawDeg) && std::isfinite(P.PitchDeg));
		const double C = F.Curtain(T);
		HTS_CHECK(C >= 0.0 && C <= 1.0);
	}
}

HTS_TEST(FlyPath_AClimbingRoadTiltsTheCameraUp)
{
	FlyPath Flat, Climb;
	HTS_REQUIRE(Flat.Set(Line(600.0, 0.0)));
	HTS_REQUIRE(Climb.Set(Line(600.0, 120.0)));
	HTS_CHECK(Climb.At(20.0).PitchDeg > Flat.At(20.0).PitchDeg + 5.0);
	HTS_CHECK(Climb.At(40.0).Z > Climb.At(10.0).Z + 30.0);
}

HTS_TEST(FlyPath_AHairpinTurnsSmoothly)
{
	Pts P;
	for (int I = 0; I <= 20; ++I) P.push_back({ 1000.0 + I * 20.0, 2000.0, 50.0 });                       // 400 m straight
	for (int I = 1; I <= 12; ++I)                                                                           // then a half circle of radius 25 m
	{
		const double A = I * 3.14159265358979 / 12.0;
		P.push_back({ 1400.0 + 25.0 * std::sin(A), 2025.0 - 25.0 * std::cos(A), 50.0 });
	}
	for (int I = 1; I <= 20; ++I) P.push_back({ 1400.0 - I * 20.0, 2050.0, 50.0 });                       // and back
	FlyPath F;
	HTS_REQUIRE(F.Set(P, 11.0, 8.0, 1.0));
	double Worst = 0.0;
	FlyPose Prev = F.At(0.0);
	for (double T = 0.1; T < F.Duration(); T += 0.1)
	{
		const FlyPose Now = F.At(T);
		Worst = std::max(Worst, YawGap(Now.YawDeg, Prev.YawDeg));
		HTS_CHECK(std::hypot(Now.X - Prev.X, Now.Y - Prev.Y) < 2.0);                                        // no jumps: 1.1 m per tenth of a second, with room
		Prev = Now;
	}
	HTS_CHECK_MSG(Worst < 12.0, "the camera turned " + std::to_string(Worst) + " degrees in a tenth of a second");
}

HTS_TEST(FlyPath_ReducedMotionIsNearlyStill)
{
	FlyPath F;
	HTS_REQUIRE(F.Set(Line(500.0), 0.0));
	HTS_CHECK(F.Duration() > 100.0);
	HTS_CHECK(std::hypot(F.At(10.0).X - F.At(0.0).X, F.At(10.0).Y - F.At(0.0).Y) < 5.0);
	HTS_CHECK(YawGap(F.At(3.0).YawDeg, F.At(0.0).YawDeg) < 0.5);                                         // no sway either
}

HTS_TEST(FlyPath_BrokenPathsAreRefusedAndLeaveNothingBehind)
{
	const double Nan = std::numeric_limits<double>::quiet_NaN();
	FlyPath F;
	HTS_REQUIRE(F.Set(Line(500.0)));
	HTS_CHECK(!F.Set(Pts()));
	HTS_CHECK(F.IsEmpty());                                                                                // a refused path does not keep the old one
	HTS_CHECK_NEAR(F.Duration(), 0.0, 1e-12);
	const FlyPose Empty = F.At(5.0);
	HTS_CHECK_NEAR(Empty.X, 0.0, 1e-12);
	HTS_CHECK_NEAR(F.Curtain(1.0), 0.0, 1e-12);
	HTS_CHECK(!F.Set(Pts{ { 1.0, 2.0, 3.0 } }));
	HTS_CHECK(!F.Set(Pts{ { 1.0, 2.0, 3.0 }, { 1.0, 2.0, 9.0 }, { 1.2, 2.1, 3.0 } }));                     // the same spot again and again
	HTS_CHECK(!F.Set(Pts{ { 0.0, 0.0, 0.0 }, { 20.0, 0.0, 0.0 } }));                                        // shorter than three steps
	HTS_CHECK(!F.Set(Pts{ { Nan, 0.0, 0.0 }, { 500.0, 0.0, Nan } }));
	Pts WithNan = Line(400.0);
	WithNan.insert(WithNan.begin() + 3, { Nan, Nan, Nan });
	HTS_CHECK(F.Set(WithNan));                                                                              // a bad point in the middle is dropped, the road is still flown
	HTS_CHECK(F.Set(Line(400.0), Nan, Nan, Nan));                                                           // odd settings fall back to the defaults
	HTS_CHECK(F.Duration() > 0.0 && std::isfinite(F.At(3.0).Z));
}

HTS_TEST(FlyPath_TheFileIsReadAndBadEntriesAreSkippedWithAReason)
{
	std::vector<std::string> Problems;
	const FlyPaths Good = FlyPathsFromJson(R"({"paths":[{"id":"a","points":[[0,0,0],[100,0,0],[200,0,5],[300,0,5],[400,0,9]]},{"id":"b","points":[[0,0,0],[1,0,0]]},{"points":[]},{"id":"c"}]})", Problems);
	HTS_CHECK_EQ(Good.Items.size(), size_t(1));
	HTS_CHECK_EQ(Good.Items[0].Id, std::string("a"));
	HTS_CHECK_EQ(Problems.size(), size_t(3));
	Problems.clear();
	HTS_CHECK(FlyPathsFromJson("not json", Problems).Items.empty() && Problems.size() == 1);
	Problems.clear();
	HTS_CHECK(FlyPathsFromJson("{}", Problems).Items.empty() && Problems.size() == 1);
}

HTS_TEST(FlyPath_TheRealMenuPathsAreOnTheRealRoads)
{
	std::vector<std::string> Problems;
	const FlyPaths P = FlyPathsFromJson(HtsUiTest::MustReadProjectFile("Data/Ui/menu_paths.json"), Problems);
	for (const std::string& S : Problems) HTS_FAIL(S);
	HTS_CHECK_EQ(P.Items.size(), size_t(3));                                                                // one for each start area of the world map
	for (const FlyPaths::Item& I : P.Items)
	{
		HTS_CHECK_MSG(I.Path.LengthM() >= 300.0, I.Id + " is too short for a flight");
		HTS_CHECK_MSG(I.Path.Duration() >= 25.0 && I.Path.Duration() <= 120.0, I.Id + ": a pass of " + std::to_string(I.Path.Duration()) + " s");
		for (double T = 0.0; T < I.Path.Duration(); T += 1.0)
		{
			const FlyPose Pose = I.Path.At(T);
			HTS_CHECK(std::isfinite(Pose.X) && std::isfinite(Pose.Y) && std::isfinite(Pose.Z));
			HTS_CHECK_MSG(Pose.PitchDeg > -35.0 && Pose.PitchDeg < 25.0, I.Id + ": the camera looks at the sky or the floor: pitch " + std::to_string(Pose.PitchDeg) + " at " + std::to_string(T) + " s of " + std::to_string(I.Path.Duration()));
		}
	}
}

HTS_TEST(FlyPath_TheSpeedCanBeChangedForReducedMotionWithoutRebuildingThePath)
{
	FlyPath F;
	HTS_REQUIRE(F.Set(Line(600.0), 11.0));
	const double Fast = F.Duration();
	F.SetSpeed(0.0);
	HTS_CHECK(F.Duration() > Fast * 10.0);
	HTS_CHECK(std::hypot(F.At(10.0).X - F.At(0.0).X, F.At(10.0).Y - F.At(0.0).Y) < 5.0);
	F.SetSpeed(11.0);
	HTS_CHECK_NEAR(F.Duration(), Fast, 1e-9);
	F.SetSpeed(std::numeric_limits<double>::quiet_NaN());                                  // a bad speed is the default speed
	HTS_CHECK_NEAR(F.Duration(), Fast, 1e-9);
	FlyPath Empty;
	Empty.SetSpeed(5.0);                                                                    // on an empty path: nothing happens
	HTS_CHECK(Empty.IsEmpty() && Empty.Duration() == 0.0);
}
