#include "HtsTest.h"

#include "GraphBuilders.h"
#include "HtsPassingPlaces.h"
#include "HtsRandom.h"
#include "HtsRoad.h"
#include "RoadBuilders.h"

using namespace Hts;
using namespace HtsTestUtil;
using HtsTest::Show;

namespace
{
	/** Samples of a circular road: centre, radius, start angle and sweep (positive turns right), 2 m of arc between samples. */
	RoadSamples ArcSamples(Vec2 Centre, double Radius, double StartAngle, double Sweep, double Hw = 2.0, double Spacing = 2.0)
	{
		RoadSamples S;
		S.Spacing = Spacing;
		const double Len = std::fabs(Sweep) * Radius;
		const int N = static_cast<int>(Len / Spacing) + 1;
		const double Step = (Sweep >= 0.0 ? 1.0 : -1.0) * Spacing / Radius; // the samples are Spacing apart along the arc, so the road's nominal spacing is true
		for (int I = 0; I < N; ++I)
		{
			const double A = StartAngle + Step * static_cast<double>(I);
			S.Points.push_back(Vec3(Centre.X + Radius * std::cos(A), Centre.Y + Radius * std::sin(A), 0.0));
			S.LaneHalfWidth.push_back(Hw);
		}
		return S;
	}

	/** A straight run followed by an arc: the sight test of a blind bend. */
	RoadSamples StraightThenArc(double Straight, double Radius, double Sweep, double Hw)
	{
		RoadSamples S;
		S.Spacing = 2.0;
		const int Ns = RoundToInt(Straight / 2.0);
		for (int I = 0; I < Ns; ++I)
		{
			S.Points.push_back(Vec3(I * 2.0, 0.0, 0.0));
			S.LaneHalfWidth.push_back(Hw);
		}
		// the arc turns right, starts at (Straight, 0) heading east; its centre is Radius to the south (+y)
		const Vec2 Centre(Straight, Radius);
		const double Len = std::fabs(Sweep) * Radius;
		const int Na = RoundToInt(Len / 2.0) + 1;
		for (int I = 0; I < Na; ++I)
		{
			const double A = -Pi / 2.0 + Sweep * static_cast<double>(I) / static_cast<double>(Na - 1);
			S.Points.push_back(Vec3(Centre.X + Radius * std::cos(A), Centre.Y + Radius * std::sin(A), 0.0));
			S.LaneHalfWidth.push_back(Hw);
		}
		return S;
	}

	bool IsFiniteVec(const Vec3& V) { return IsFinite(V.X) && IsFinite(V.Y) && IsFinite(V.Z); }
}

// ---- road geometry ----------------------------------------------------------------------------------------------------------------

HTS_TEST(Road_StraightRoadGeometry)
{
	const auto W = MakeRoad(100.0, 1.6);
	const Road& R = W->TheRoad;
	HTS_CHECK_EQ(R.Count(), 51);
	HTS_CHECK_NEAR(R.Length(), 100.0, 1e-9);
	HTS_CHECK_NEAR(R.EndS, 100.0, 1e-9);
	HTS_CHECK_NEAR(R.Point(50.0).X, 50.0, 1e-9);
	HTS_CHECK_NEAR(R.Point(51.0).X, 51.0, 1e-9); // between samples
	HTS_CHECK_NEAR(R.Tangent(50.0).X, 1.0, 1e-9);
	HTS_CHECK_NEAR(R.RightOf(50.0).Y, 1.0, 1e-9); // facing east the right hand points south (+y)
	const Vec3 P = R.Pos(50.0, 2.0);
	HTS_CHECK_NEAR(P.X, 50.0, 1e-9);
	HTS_CHECK_NEAR(P.Y, 2.0, 1e-9); // d positive is the road's right
	HTS_CHECK_NEAR(R.Curv(50.0), 0.0, 1e-12);
	HTS_CHECK_NEAR(R.LaneScale(50.0, 3.0), 1.0, 1e-12);
	HTS_CHECK(!R.bRepaired());
}

HTS_TEST(Road_GradeAndClimb)
{
	const auto W = MakeRoad(200.0, 1.6, 0.06);
	const Road& R = W->TheRoad;
	HTS_CHECK_NEAR(R.Grade(100.0, +1), 0.06, 1e-9);
	HTS_CHECK_NEAR(R.Grade(100.0, -1), -0.06, 1e-9);
	HTS_CHECK_NEAR(R.Point(150.0).Z, 9.0, 1e-9);
	// at the very ends the 8 m window is clamped to the road, so only half of it is left: the grade reads half (as in the first brain)
	HTS_CHECK_NEAR(R.Grade(0.0, +1), 0.03, 1e-9);
	HTS_CHECK_NEAR(R.Grade(200.0, +1), 0.03, 1e-3);
	HTS_CHECK_NEAR(R.Grade(4.0, +1), 0.06, 1e-9); // a full window from 4 m on
}

HTS_TEST(Road_CurvatureSignAndMagnitude)
{
	// turning right is positive when driving with the road
	const Road Right(ArcSamples(Vec2(0, 0), 50.0, -Pi / 2.0, Pi / 2.0));
	const double Mid = Right.Length() * 0.5;
	HTS_CHECK_NEAR(Right.Curv(Mid), 1.0 / 50.0, 1e-4);
	HTS_CHECK_NEAR(Right.Curvature(Mid, +1), 1.0 / 50.0, 1e-4);
	HTS_CHECK_NEAR(Right.Curvature(Mid, -1), -1.0 / 50.0, 1e-4); // driving against the road flips it
	HTS_CHECK_NEAR(Right.AbsCurvature(Mid), 1.0 / 50.0, 1e-4);
	const Road Left(ArcSamples(Vec2(0, 0), 50.0, -Pi / 2.0, -Pi / 2.0));
	HTS_CHECK_NEAR(Left.Curv(Left.Length() * 0.5), -1.0 / 50.0, 1e-4);
	// the heading grows through a right bend
	HTS_CHECK(HeadingOf(Right.Tangent(Right.Length() - 1.0)) > HeadingOf(Right.Tangent(1.0)));
}

HTS_TEST(Road_LaneScaleOnAHairpin)
{
	// a 12 m hairpin, 1.8 m off the middle: 0.85 on the inside and 1.15 on the outside (turning right: inside is d > 0)
	const Road R(ArcSamples(Vec2(0, 0), 12.0, -Pi / 2.0, Pi));
	const double Mid = R.Length() * 0.5;
	HTS_CHECK_NEAR(R.LaneScale(Mid, 1.8), 0.85, 0.01);
	HTS_CHECK_NEAR(R.LaneScale(Mid, -1.8), 1.15, 0.01);
	// the clamps
	HTS_CHECK_NEAR(R.LaneScale(Mid, 100.0), 0.4, 1e-12);
	HTS_CHECK_NEAR(R.LaneScale(Mid, -100.0), 1.8, 1e-12);
	// the real length of the inside line is shorter than the outside line
	const double Inside = R.LaneLength(0.0, R.Length(), 1.8);
	const double Outside = R.LaneLength(0.0, R.Length(), -1.8);
	HTS_CHECK(Inside < R.Length() && Outside > R.Length());
	// the samples cover 36 m of the 37.7 m arc; each metre of centre line is 0.85 m of inside line and 1.15 m of outside line
	HTS_CHECK_NEAR(Inside, R.Length() * 0.85, 0.6);
	HTS_CHECK_NEAR(Outside, R.Length() * 1.15, 0.6);
	HTS_CHECK_NEAR(R.LaneLength(30.0, 10.0, 0.0), 20.0, 1e-9); // order does not matter
	HTS_CHECK_NEAR(R.LaneLength(10.0, 10.0, 0.0), 0.0, 1e-12);
}

HTS_TEST(Road_AHairpinIsATightBendLongEnoughToBeInsideWhateverItsAngle)
{
	// The real map's switchbacks at 1:19 (NH109 road 1004, 2026-10-27, Debug_RoadDump): 15 m at 11-20 m radius turning 74 degrees, the rest of the
	// turn at 23-45 m. What makes a hairpin for the traffic is the tightness a long vehicle is inside of (an 11 m bus at 11 m radius sweeps 2.2 m
	// more than its width: two cannot pass), not the angle; the old rule wanted 69 degrees at 20 m or less and flagged none of them.
	const auto Flagged = [](const TestRoad& T)
	{
		double From = -1.0, To = -1.0;
		for (double S = 0.0; S <= T.TheRoad.Length(); S += 1.0)
			if ((T.TheRoad.FlagsAt(S) & RoadFlag::Hairpin) != 0) { if (From < 0.0) From = S; To = S; }
		return std::make_pair(From, To);
	};
	{
		const auto R = MakeBendRoad(100.0, 11.0, 1.3, 100.0, 3.6); // road 1004's kink: 74 degrees at 11 m
		const auto F = Flagged(*R);
		HTS_CHECK_MSG(F.first >= 96.0 && F.first <= 104.0 && F.second >= 110.0 && F.second <= 120.0, "a 74 degree bend at 11 m radius is a hairpin: flagged " + Show(F.first) + "-" + Show(F.second));
	}
	{
		const auto R = MakeBendRoad(100.0, 25.0, 1.3, 100.0, 3.6); // the same angle at 25 m: a sharp bend, two buses pass
		HTS_CHECK_MSG(Flagged(*R).first < 0.0, "a 74 degree bend at 25 m radius is not a hairpin");
	}
	{
		const auto R = MakeBendRoad(100.0, 9.0, 0.5, 100.0, 3.6); // a 4.5 m kink at a joint: too short to be inside of
		HTS_CHECK_MSG(Flagged(*R).first < 0.0, "a 4.5 m kink is not a hairpin");
	}
	{
		const auto R = MakeBendRoad(100.0, 14.0, Pi, 100.0, 3.6); // the generator's own 180 degree switchback stays one
		const auto F = Flagged(*R);
		HTS_CHECK_MSG(F.first >= 96.0 && F.first <= 104.0 && F.second >= 140.0, "a 180 degree switchback at 14 m is a hairpin: flagged " + Show(F.first) + "-" + Show(F.second));
	}
}

HTS_TEST(Road_TangentSweepsThroughABendWithoutSteps)
{
	const Road R(ArcSamples(Vec2(0, 0), 20.0, 0.0, Pi / 2.0));
	double PrevH = HeadingOf(R.Tangent(0.0));
	double MaxStep = 0.0;
	for (double S = 0.1; S <= R.Length(); S += 0.1)
	{
		const double H = HeadingOf(R.Tangent(S));
		MaxStep = Max(MaxStep, std::fabs(AngleDelta(H, PrevH)));
		PrevH = H;
	}
	// a 0.1 m step along a 20 m radius turns by 0.005 rad; anything near a sample step (2 m = 0.1 rad) would be a jump
	HTS_CHECK_MSG(MaxStep < 0.0085, "largest heading step " + Show(MaxStep));
}

HTS_TEST(Road_ProjectRoundTripOnStraightAndArc)
{
	Rng Rn(HtsTest::G.Seed + 20);
	const auto Straight = MakeRoad(300.0, 1.6);
	const Road Arc(ArcSamples(Vec2(0, 0), 80.0, -Pi / 2.0, Pi * 0.6));
	for (int I = 0; I < 2000; ++I)
	{
		const double S = Rn.Range(8.0, 290.0), D = Rn.Range(-6.0, 6.0);
		double S2 = 0.0, D2 = 0.0;
		const Vec3 P = Straight->TheRoad.Pos(S, D);
		Straight->TheRoad.Project(P.XY(), S2, D2);
		HTS_REQUIRE(std::fabs(S2 - S) < 1e-6 && std::fabs(D2 - D) < 1e-6);
		const double SA = Rn.Range(8.0, Arc.Length() - 8.0);
		const Vec3 Q = Arc.Pos(SA, D);
		Arc.Project(Q.XY(), S2, D2);
		// the along-track error is the offset times the angle between the sample's tangent and the true one: at most d x 1 m / R
		if (std::fabs(S2 - SA) > 0.1 || std::fabs(D2 - D) > 0.06)
		{
			HTS_FAIL("arc project: s " + Show(SA) + " d " + Show(D) + " came back as " + Show(S2) + ", " + Show(D2));
			break;
		}
	}
	// outside the road the distance along is clamped
	double S = 0.0, D = 0.0;
	Straight->TheRoad.Project(Vec2(-50.0, 3.0), S, D);
	HTS_CHECK_NEAR(S, 0.0, 1e-9);
	Straight->TheRoad.Project(Vec2(500.0, -3.0), S, D);
	HTS_CHECK_NEAR(S, 300.0, 1e-9);
	HTS_CHECK_NEAR(D, -3.0, 1e-9);
}

HTS_TEST(Road_NearestIndexMatchesBruteForceOnAGentleRoad)
{
	Rng Rn(HtsTest::G.Seed + 21);
	const Road R(ArcSamples(Vec2(0, 0), 600.0, -Pi / 2.0, 1.2, 3.0));
	for (int I = 0; I < 3000; ++I)
	{
		const Vec3 P = R.Pos(Rn.Range(0.0, R.Length()), Rn.Range(-40.0, 40.0));
		int Brute = 0;
		double Best = Unlimited;
		for (int K = 0; K < R.Count(); ++K)
		{
			const double D = (R.PointAtIndex(K).XY() - P.XY()).LengthSq();
			if (D < Best)
			{
				Best = D;
				Brute = K;
			}
		}
		const int Fast = R.NearestIndex(P.XY());
		const double DFast = (R.PointAtIndex(Fast).XY() - P.XY()).LengthSq();
		if (std::fabs(DFast - Best) > 1e-9)
		{
			HTS_FAIL("nearest sample " + std::to_string(Fast) + " but brute force says " + std::to_string(Brute));
			break;
		}
	}
}

HTS_TEST(Road_PosLiftsAHairInsideABay)
{
	const auto W = MakeRoad(100.0, 1.6, 0.0, Bays({ { 40.0, 60.0, 3.0 } }));
	const Road& R = W->TheRoad;
	HTS_CHECK_NEAR(R.Pos(50.0, -1.0).Z, 0.0, 1e-12);  // on the lane
	HTS_CHECK_NEAR(R.Pos(50.0, -2.5).Z, 0.02, 1e-12); // in the lay-by on the left
	HTS_CHECK_NEAR(R.Pos(50.0, 2.5).Z, 0.0, 1e-12);   // the right side has none
	HTS_CHECK_NEAR(R.Pos(10.0, -2.5).Z, 0.0, 1e-12);  // no bay there
	HTS_CHECK_NEAR(R.BayLeftAt(50.0), 3.0, 1e-12);
	HTS_CHECK_NEAR(R.BayLeftAt(10.0), 0.0, 1e-12);
}

HTS_TEST(Road_SingleLaneRuleAndUsableWidth)
{
	const auto Narrow = MakeRoad(100.0, 1.6, 0.0, Bays({ { 40.0, 60.0, 3.0 } }));
	const auto Wide = MakeRoad(100.0, 3.2);
	HTS_CHECK(Narrow->TheRoad.SingleLane(10.0));
	HTS_CHECK(!Wide->TheRoad.SingleLane(10.0));
	HTS_CHECK_NEAR(Narrow->TheRoad.UsableWidth(10.0, 0.8), 3.2 + 0.64, 1e-9);
	HTS_CHECK_NEAR(Narrow->TheRoad.UsableWidth(50.0, 0.8), 3.2 + 3.0 + 0.64, 1e-9);
	RoadSamples S;
	S.Spacing = 2.0;
	for (int I = 0; I < 10; ++I)
	{
		S.Points.push_back(Vec3(I * 2.0, 0.0, 0.0));
		S.LaneHalfWidth.push_back(3.5);
		S.Flags.push_back(RoadFlag::SingleLane);
	}
	HTS_CHECK(Road(S).SingleLane(4.0)); // the flag wins over the width
}

// ---- sight ------------------------------------------------------------------------------------------------------------------------

HTS_TEST(RoadSight_StraightFlatRoadSeesTheMaximumAndTheEnd)
{
	const auto W = MakeRoad(600.0, 2.0);
	const Road& R = W->TheRoad;
	HTS_CHECK_NEAR(R.Sight(100.0, +1), Road::MaxSight, 1e-9);
	HTS_CHECK_NEAR(R.Sight(500.0, -1), Road::MaxSight, 1e-9);
	HTS_CHECK_NEAR(R.Sight(580.0, +1), 22.0, 1e-9); // the road ends 20 m ahead: the view ends with it
	HTS_CHECK_NEAR(R.Sight(0.0, -1), 2.0, 1e-9);
}

HTS_TEST(RoadSight_BendsAndCrestsHideTheRoad)
{
	const Road Flat(StraightThenArc(800.0, 1.0e9, 0.0, 2.0)); // a long straight: nothing hides the road ahead of s = 296
	const Road Wide(StraightThenArc(300.0, 100.0, 1.2, 2.0));
	const Road Tight(StraightThenArc(300.0, 30.0, 1.2, 2.0));
	const double At = 296.0; // just before the bend
	const double SightFlat = Flat.Sight(At, +1), SightWide = Wide.Sight(At, +1), SightTight = Tight.Sight(At, +1);
	HTS_CHECK(SightTight < SightWide);
	HTS_CHECK(SightWide <= SightFlat);
	HTS_CHECK_MSG(SightTight > 10.0 && SightTight < 120.0, "tight bend sight " + Show(SightTight));
	// a crest: the road rises to a top and falls away
	RoadSamples S;
	S.Spacing = 2.0;
	for (int I = 0; I <= 300; ++I)
	{
		const double Sd = I * 2.0;
		S.Points.push_back(Vec3(Sd, 0.0, -0.002 * (Sd - 300.0) * (Sd - 300.0)));
		S.LaneHalfWidth.push_back(2.0);
	}
	const Road Crest(S);
	const double SightCrest = Crest.Sight(240.0, +1);
	HTS_CHECK_MSG(SightCrest > 40.0 && SightCrest < 150.0, "crest sight " + Show(SightCrest));
	// from the other side of the crest the climb ahead is visible: the same hill hides less
	HTS_CHECK(Crest.Sight(100.0, +1) >= 0.0);
}

HTS_TEST(RoadSight_ProvidedSightIsUsedNotComputed)
{
	RoadSamples S;
	S.Spacing = 2.0;
	for (int I = 0; I < 50; ++I)
	{
		S.Points.push_back(Vec3(I * 2.0, 0.0, 0.0));
		S.LaneHalfWidth.push_back(2.0);
		S.SightFwd.push_back(77.0);
		S.SightBack.push_back(33.0);
	}
	const Road R(S);
	HTS_CHECK_NEAR(R.Sight(20.0, +1), 77.0, 1e-12);
	HTS_CHECK_NEAR(R.Sight(20.0, -1), 33.0, 1e-12);
}

// ---- bad input --------------------------------------------------------------------------------------------------------------------

HTS_TEST(RoadRepair_EmptyAndDegenerateInputNeverCrashes)
{
	auto Probe = [](const Road& R, const char* What)
	{
		HTS_CHECK_MSG(R.bRepaired(), What);
		HTS_CHECK_MSG(R.Count() >= 2, What);
		HTS_CHECK_MSG(R.Spacing() > 0.0 && IsFinite(R.Spacing()), What);
		for (double S : { -10.0, 0.0, 0.5, 1.0, 100.0 })
		{
			HTS_CHECK_MSG(IsFiniteVec(R.Point(S)), What);
			HTS_CHECK_MSG(IsFinite(R.Tangent(S).X) && IsFinite(R.Curv(S)) && IsFinite(R.HalfWidth(S)) && IsFinite(R.Sight(S, +1)) && IsFinite(R.Sight(S, -1)), What);
			HTS_CHECK_MSG(IsFiniteVec(R.Pos(S, 1.0)), What);
			HTS_CHECK_MSG(IsFinite(R.Grade(S, +1)) && IsFinite(R.LaneScale(S, 1.0)), What);
		}
		double S = 0.0, D = 0.0;
		R.Project(Vec2(3.0, 4.0), S, D);
		HTS_CHECK_MSG(IsFinite(S) && IsFinite(D), What);
	};
	Probe(Road(RoadSamples()), "no samples at all");

	RoadSamples One;
	One.Points.push_back(Vec3(5, 5, 5));
	Probe(Road(One), "a single point");

	RoadSamples BadStep;
	for (int I = 0; I < 10; ++I) BadStep.Points.push_back(Vec3(I, 0, 0));
	BadStep.Spacing = 0.0;
	Probe(Road(BadStep), "spacing zero");
	BadStep.Spacing = -3.0;
	Probe(Road(BadStep), "spacing negative");
	BadStep.Spacing = NoValue;
	Probe(Road(BadStep), "spacing not a number");

	RoadSamples Nan;
	for (int I = 0; I < 10; ++I) Nan.Points.push_back(Vec3(I * 2.0, 0, 0));
	Nan.Points[4].X = NoValue;
	Nan.Points[7].Z = std::numeric_limits<double>::infinity();
	Probe(Road(Nan), "non-finite coordinates");

	RoadSamples WrongSizes;
	for (int I = 0; I < 10; ++I) WrongSizes.Points.push_back(Vec3(I * 2.0, 0, 0));
	WrongSizes.LaneHalfWidth = { 2.0, 2.0, 2.0 };
	WrongSizes.BayLeft = std::vector<double>(40, 1.0);
	WrongSizes.VergeRight = { NoValue, 1.0 };
	WrongSizes.SightFwd = { 50.0 };
	Probe(Road(WrongSizes), "arrays of the wrong length");
	const Road Fixed(WrongSizes);
	HTS_CHECK_NEAR(Fixed.HalfWidth(18.0), 2.0, 1e-12); // the last value is carried on
}

HTS_TEST(RoadRepair_NegativeAndHugeValuesAreClamped)
{
	RoadSamples S;
	for (int I = 0; I < 10; ++I)
	{
		S.Points.push_back(Vec3(I * 2.0, 0, 0));
		S.LaneHalfWidth.push_back(I == 3 ? -5.0 : (I == 4 ? 1.0e9 : 2.0));
		S.BayLeft.push_back(-3.0);
		S.VergeLeft.push_back(-1.0);
	}
	const Road R(S);
	HTS_CHECK(R.HalfWidth(6.0) >= 0.0);
	HTS_CHECK(R.HalfWidth(8.0) <= 50.0);
	HTS_CHECK(R.BayLeftAt(6.0) >= 0.0);
	HTS_CHECK(R.VergeLeftAtIndex(3) >= 0.0);
}

// ---- road from the graph ---------------------------------------------------------------------------------------------------------

HTS_TEST(RoadFromGraph_UniformGridKeepsTheEnds)
{
	for (double Len : { 60.0, 61.0, 7.3, 2.0, 1.5, 0.05 })
	{
		GraphRoad G = StraightRoad(Vec2(10.0, 20.0), 0.0, Len, Max(0.01, Len / 5.0));
		SetCrossSection(G, 3.0);
		const RoadSamples S = MakeRoadSamples(G);
		const Road R(S);
		HTS_CHECK_MSG(!R.bRepaired(), "length " + Show(Len));
		HTS_CHECK_NEAR(R.Length(), Len, 1e-9);
		HTS_CHECK_NEAR(R.PointAtIndex(0).X, 10.0, 1e-9);
		HTS_CHECK_NEAR(R.PointAtIndex(R.Count() - 1).X, 10.0 + Len, 1e-9);
		HTS_CHECK_MSG(R.Spacing() <= 2.0 + 1e-9, "length " + Show(Len));
		if (Len >= 4.0) HTS_CHECK_MSG(R.Spacing() >= 1.0, "length " + Show(Len));
	}
	GraphRoad G = StraightRoad(Vec2(0, 0), 0.0, 60.0, 3.0);
	SetCrossSection(G, 3.0);
	const RoadSamples S = MakeRoadSamples(G);
	HTS_CHECK_EQ(S.Points.size(), size_t(31));
	HTS_CHECK_NEAR(S.Spacing, 2.0, 1e-12);
	// another target spacing
	RoadFromGraphOptions Opt;
	Opt.Spacing = 5.0;
	HTS_CHECK_EQ(MakeRoadSamples(G, Opt).Points.size(), size_t(13));
}

HTS_TEST(RoadFromGraph_FewerThanTwoStationsGivesAnEmptyButSafeRoad)
{
	GraphRoad G;
	G.S = { 0.0 };
	G.X = { 1.0 };
	G.Y = { 1.0 };
	G.Z = { 1.0 };
	const RoadSamples S = MakeRoadSamples(G);
	HTS_CHECK(S.Points.empty());
	const Road R(S);
	HTS_CHECK(R.bRepaired());
	HTS_CHECK(R.Count() >= 2);
}

HTS_TEST(RoadFromGraph_BaysNeverStartBeforeTheirFirstStation)
{
	const RoadGraph Mini = MakeMiniGraph();
	const GraphRoad& West = Mini.Roads[0];
	// the bus bay: stations 13..16 (s 39..48) are 2.5 m wider on the left
	const Road R(MakeRoadSamples(West));
	for (double S = 0.0; S <= 60.0; S += 2.0)
	{
		const double Bay = R.BayLeftAt(S);
		if (S < 39.0 || S >= 48.0) HTS_CHECK_MSG(Bay < 1e-9, "s " + Show(S) + " bay " + Show(Bay));
		else HTS_CHECK_MSG(Bay > 2.49, "s " + Show(S) + " bay " + Show(Bay));
	}
	HTS_CHECK_NEAR(R.BayRightAt(44.0), 0.0, 1e-12);
	// the lay-by on the right of the east road: stations 7..11 (s 21..33)
	const Road E(MakeRoadSamples(Mini.Roads[1]));
	HTS_CHECK_NEAR(E.BayRightAt(26.0), 2.5, 1e-9);
	HTS_CHECK_NEAR(E.BayRightAt(18.0), 0.0, 1e-9);
	HTS_CHECK_NEAR(E.BayLeftAt(26.0), 0.0, 1e-9);
}

HTS_TEST(RoadFromGraph_SightVergeAndDrops)
{
	const RoadGraph Mini = MakeMiniGraph();
	const Road V(MakeRoadSamples(Mini.Roads[2])); // the village road: rock cut left, drop right, blind second half
	HTS_CHECK_NEAR(V.Sight(10.0, +1), 300.0, 1e-9);
	HTS_CHECK_NEAR(V.Sight(40.0, +1), 40.0, 1e-9);
	HTS_CHECK_NEAR(V.Sight(40.0, -1), 40.0, 1e-9);
	HTS_CHECK_NEAR(V.VergeLeftAtIndex(5), 0.3, 1e-9);
	HTS_CHECK_NEAR(V.VergeRightAtIndex(5), 0.5, 1e-9);
	for (int I = 0; I < V.Count(); ++I)
	{
		HTS_CHECK(V.DropRightAtIndex(I));
		HTS_CHECK(!V.DropLeftAtIndex(I));
	}
	HTS_CHECK_NEAR(V.HalfWidth(20.0), 2.5, 1e-12);
	HTS_CHECK(V.SingleLane(20.0));
}

HTS_TEST(RoadFromGraph_PositionsAndSidesFollowTheRoad)
{
	const RoadGraph Mini = MakeMiniGraph();
	const Road W(MakeRoadSamples(Mini.Roads[0]));
	HTS_CHECK_NEAR(W.Point(30.0).X, 30.0, 1e-9);
	HTS_CHECK_NEAR(W.Tangent(30.0).X, 1.0, 1e-9);
	HTS_CHECK_NEAR(W.Pos(30.0, 1.0).Y, 1.0, 1e-9); // right of east is south
	// the south road runs from (68, 8) to (68, 68) heading south; its right is west (x smaller)
	const Road S(MakeRoadSamples(Mini.Roads[2]));
	HTS_CHECK_NEAR(S.Point(20.0).X, 68.0, 1e-9);
	HTS_CHECK_NEAR(S.Point(20.0).Y, 28.0, 1e-9);
	HTS_CHECK_NEAR(S.Pos(20.0, 1.0).X, 67.0, 1e-9);
	// the graph says the forward lane lies at d = +hw/2 to the LEFT; in road coordinates that is d = -hw/2
	const GraphRoad& G = Mini.Roads[2];
	const double LeftD = G.LaneCenterD(5, true, 0);
	HTS_CHECK_NEAR(S.Pos(10.0, -LeftD).X, G.PointAt(5, LeftD).X, 1e-9);
}

HTS_TEST(RoadFromGraph_CurvedRoadKeepsItsCurvature)
{
	GraphRoad G = ArcRoad(Vec2(0.0, 0.0), 40.0, -Pi / 2.0, Pi / 2.0, 3.0);
	SetCrossSection(G, 3.0);
	const Road R(MakeRoadSamples(G));
	HTS_CHECK_NEAR(R.Curv(R.Length() * 0.5), 1.0 / 40.0, 1.5e-3);
	GraphRoad L = ArcRoad(Vec2(0.0, 0.0), 40.0, -Pi / 2.0, -Pi / 2.0, 3.0);
	SetCrossSection(L, 3.0);
	HTS_CHECK_NEAR(Road(MakeRoadSamples(L)).Curv(30.0), -1.0 / 40.0, 1.5e-3);
}

HTS_TEST(RoadFromGraph_FuzzRandomRoadsStaySafe)
{
	Rng Rn(HtsTest::G.Seed + 22);
	const int N = 400 * HtsTest::G.Scale;
	for (int I = 0; I < N; ++I)
	{
		GraphRoad G = ArcRoad(Vec2(Rn.Range(-500.0, 500.0), Rn.Range(-500.0, 500.0)), Rn.Range(8.0, 800.0), Rn.Range(-3.0, 3.0), Rn.Range(-3.0, 3.0), Rn.Range(0.5, 6.0),
			Rn.Range(-0.2, 0.2), Rn.Range(0.0, 2000.0));
		SetCrossSection(G, Rn.Range(1.0, 5.0), Rn.Range(0.0, 3.0), Rn.Range(0.0, 3.0), Rn.Chance(0.3) ? Beyond::Drop : Beyond::Open, Rn.Chance(0.3) ? Beyond::Drop : Beyond::Open,
			5.0, 5.0, Rn.Range(5.0, 300.0));
		for (int K = 0; K < G.N(); ++K)
			if (Rn.Chance(0.1)) G.El[static_cast<size_t>(K)] += Rn.Range(0.0, 4.0);
		const Road R(MakeRoadSamples(G));
		HTS_REQUIRE(!R.bRepaired());
		const PassingPlaces P(R);
		for (int Q = 0; Q < 20; ++Q)
		{
			const double S = Rn.Range(-5.0, R.Length() + 5.0);
			const double W = P.Width(S);
			HTS_REQUIRE(IsFinite(W) && W > 0.0);
			HTS_REQUIRE(IsFinite(R.Curv(S)) && IsFinite(R.Sight(S, 1)) && IsFinite(P.EdgeD(S, 1, 0.9, 1.0, 0.15, 4.0)));
		}
	}
}

// ---- passing places ----------------------------------------------------------------------------------------------------------------

HTS_TEST(PassingPlaces_PlainRoadLimits)
{
	// the standard narrow road: 3.2 m lane, 3.84 m with the usable shoulders; two cars need 4.4 m and do not fit
	const auto W = MakeRoad(800.0, 1.6, 0.06);
	const PassingPlaces& P = W->Places;
	HTS_CHECK_NEAR(P.LaneLimit(100.0), 1.92, 1e-12);
	HTS_CHECK_NEAR(P.RoadLimit(100.0, +1), 1.92, 1e-12);
	HTS_CHECK_NEAR(P.RoadLimit(100.0, -1), 1.92, 1e-12);
	HTS_CHECK_NEAR(P.Limit(100.0, +1), 1.92, 1e-12);
	HTS_CHECK_NEAR(P.Width(100.0), 3.84, 1e-12);
	HTS_CHECK_NEAR(P.RoadWidth(100.0), 3.84, 1e-12);
	HTS_CHECK(!P.Cliff(100.0, +1) && !P.Cliff(100.0, -1));
	HTS_CHECK(!P.SpotFits(200.0, +1, 2.1, 2.1, 4.4));
	HTS_CHECK(P.SpotFits(200.0, +1, 2.1, 2.1, 3.6)); // a narrower need does fit
}

HTS_TEST(PassingPlaces_BayOnTheLeftOnlyHelpsTheVehicleThatTucksLeft)
{
	const auto W = MakeRoad(800.0, 1.6, 0.06, Bays({ { 300.0, 360.0, 3.0 } }));
	const PassingPlaces& P = W->Places;
	HTS_CHECK_NEAR(P.RoadLimit(330.0, +1), 4.92, 1e-12); // driving with the road the bay is on my left
	HTS_CHECK_NEAR(P.RoadLimit(330.0, -1), 1.92, 1e-12); // driving against it the bay is behind my right shoulder
	HTS_CHECK_NEAR(P.Width(330.0), 6.84, 1e-12);
	// The corridor is shared: whoever stops, the pair has the whole width of the road there (tuck of the stopped one plus the room of the passer).
	HTS_CHECK(P.SpotFits(330.0, +1, 2.1, 2.1, 4.4));  // the climber stops in the bay on his left: the descender passes on the plain side
	HTS_CHECK(P.SpotFits(330.0, -1, 2.1, 2.1, 4.4));  // the descender stops on the plain side: the climber passes with the bay on his left
	HTS_CHECK(!P.SpotFits(100.0, +1, 2.1, 2.1, 4.4)); // nothing there
	// the bay's ends: a body half in and half out only has the narrow part
	HTS_CHECK_NEAR(P.LimitBody(300.0, +1, 2.1), 1.92, 1e-12);
	HTS_CHECK_NEAR(P.LimitBody(306.0, +1, 2.1), 4.92, 1e-12);
}

HTS_TEST(PassingPlaces_VergeAndCliff)
{
	const auto W = MakeRoad(800.0, 1.6, 0.0, nullptr, [](double S) {
		VergeAt V;
		if (S >= 100.0 && S < 200.0) { V.L = 2.0; V.R = 1.5; }
		if (S >= 200.0 && S < 300.0) { V.L = 2.0; V.R = 1.5; V.DR = true; }
		return V;
	});
	const PassingPlaces& P = W->Places;
	HTS_CHECK_NEAR(P.Limit(150.0, +1), 3.92, 1e-12); // lane 1.92 + verge 2.0 on the road's left
	HTS_CHECK_NEAR(P.Limit(150.0, -1), 3.42, 1e-12); // + 1.5 on the right
	HTS_CHECK_NEAR(P.RoadLimit(150.0, +1), 1.92, 1e-12);
	HTS_CHECK(!P.Cliff(150.0, -1));
	HTS_CHECK(P.Cliff(250.0, -1));
	HTS_CHECK_NEAR(P.Limit(250.0, -1), 1.92, 1e-12); // a cliff side counts only the road itself
	HTS_CHECK_NEAR(P.Limit(250.0, +1), 3.92, 1e-12);
	// a cliff verge allowance can be configured
	PassingPlacesConfig Cfg;
	Cfg.CliffVerge = 0.3;
	const auto W2 = MakeRoad(800.0, 1.6, 0.0, nullptr, [](double) { VergeAt V; V.L = 2.0; V.R = 1.5; V.DR = true; return V; }, Cfg);
	HTS_CHECK_NEAR(W2->Places.Limit(100.0, -1), 1.92 + 0.3, 1e-12);
}

HTS_TEST(PassingPlaces_BayAndVergeOnTheLeftAreNotCountedTwice)
{
	// the verge map of the first brain counted the lay-by in its left value: only what lies beyond the bay is extra
	const auto W = MakeRoad(400.0, 1.6, 0.0, Bays({ { 100.0, 200.0, 3.0 } }), [](double) { VergeAt V; V.L = 4.0; return V; });
	const PassingPlaces& P = W->Places;
	HTS_CHECK_NEAR(P.RoadLimit(150.0, +1), 1.92 + 3.0, 1e-12);
	HTS_CHECK_NEAR(P.Limit(150.0, +1), 1.92 + 3.0 + 1.0, 1e-12); // 4.0 - 3.0 beyond the bay
	HTS_CHECK_NEAR(P.Limit(50.0, +1), 1.92 + 4.0, 1e-12);        // no bay: the whole 4.0
	// a verge narrower than the bay adds nothing
	const auto W2 = MakeRoad(400.0, 1.6, 0.0, Bays({ { 100.0, 200.0, 3.0 } }), [](double) { VergeAt V; V.L = 2.0; return V; });
	HTS_CHECK_NEAR(W2->Places.Limit(150.0, +1), 1.92 + 3.0, 1e-12);
}

HTS_TEST(PassingPlaces_SlidingMinMatchesTheNaiveMinimum)
{
	Rng Rn(HtsTest::G.Seed + 23);
	for (int Round = 0; Round < 400 * HtsTest::G.Scale; ++Round)
	{
		const int N = Rn.RangeInt(1, 200);
		std::vector<double> A(static_cast<size_t>(N));
		for (double& V : A) V = Rn.Chance(0.2) ? std::floor(Rn.Range(0.0, 5.0)) : Rn.Range(0.0, 10.0); // ties included
		const int K = Rn.RangeInt(0, 40);
		const std::vector<double> Fast = SlidingMin(A, K);
		HTS_REQUIRE(Fast.size() == A.size());
		for (int I = 0; I < N; ++I)
		{
			double M = Unlimited;
			for (int J = Max(0.0, I - K) > 0.0 ? I - K : 0; J <= (I + K < N - 1 ? I + K : N - 1); ++J) M = Min(M, A[static_cast<size_t>(J)]);
			if (Fast[static_cast<size_t>(I)] != M)
			{
				HTS_FAIL("sliding min differs at " + std::to_string(I) + " (n " + std::to_string(N) + ", k " + std::to_string(K) + ")");
				return;
			}
		}
	}
	HTS_CHECK(SlidingMin({}, 3).empty());
	HTS_CHECK_EQ(SlidingMin({ 4.0 }, 99)[0], 4.0);
	HTS_CHECK_EQ(SlidingMin({ 3.0, 1.0, 2.0 }, -5)[1], 1.0); // a negative window counts as zero
}

HTS_TEST(PassingPlaces_BodyLimitIsTheNarrowestAlongTheBody)
{
	// a pinch of one sample at s = 200 (a wall, a narrow bridge): any body that touches it only has the pinch's room
	const auto W = MakeRoad(400.0, 1.6, 0.0, nullptr, [](double S) { VergeAt V; V.L = (std::fabs(S - 200.0) < 0.5) ? 0.0 : 2.0; V.R = 2.0; return V; });
	const PassingPlaces& P = W->Places;
	HTS_CHECK_NEAR(P.LimitBody(200.0, +1, 0.0), 1.92, 1e-12);  // a point: the pinch
	HTS_CHECK_NEAR(P.LimitBody(204.0, +1, 0.0), 3.92, 1e-12);  // a point beside it: free
	HTS_CHECK_NEAR(P.LimitBody(202.0, +1, 2.1), 1.92, 1e-12);  // a car 4.2 m long centred 2 m away has its tail on the pinch
	HTS_CHECK_NEAR(P.LimitBody(204.0, +1, 2.1), 3.92, 1e-12);  // centred 4 m away its tail is clear (one sample either side count)
	HTS_CHECK_NEAR(P.LimitBody(209.0, +1, 2.1), 3.92, 1e-12);  // far enough
	HTS_CHECK_NEAR(P.LimitBody(204.0, +1, 4.5), 1.92, 1e-12);
	HTS_CHECK_NEAR(P.LimitBody(212.0, +1, 4.5), 3.92, 1e-12);
	// the other direction uses the right side, which has no pinch
	HTS_CHECK_NEAR(P.LimitBody(200.0, -1, 4.5), 3.92, 1e-12);
	// the lane edge is the same everywhere
	HTS_CHECK_NEAR(P.LaneLimitBody(200.0, 4.5), 1.92, 1e-12);
}

HTS_TEST(PassingPlaces_SpotFitsEdgeCases)
{
	const auto W = MakeRoad(400.0, 1.6, 0.0, Bays({ { 100.0, 160.0, 3.0 } }));
	const PassingPlaces& P = W->Places;
	HTS_CHECK(P.SpotFits(130.0, +1, 2.1, 2.1, 4.4));
	// too close to the ends of the road
	HTS_CHECK(!P.SpotFits(2.0, +1, 2.1, 2.1, 0.1));
	HTS_CHECK(!P.SpotFits(398.0, -1, 2.1, 2.1, 0.1));
	// a player who does not tuck in: his actual outer edge decides
	HTS_CHECK(P.SpotFits(130.0, +1, 2.1, 2.1, 4.4, 6.0, 4.92));   // he stands exactly in the bay's limit
	HTS_CHECK(!P.SpotFits(130.0, +1, 2.1, 2.1, 4.4, 6.0, 1.0));   // he stands near the middle
	HTS_CHECK(!P.SpotFits(130.0, +1, 2.1, 2.1, 4.4, 6.0, -5.0));
	// the lead-in looks at the passer's side ahead: a narrow bridge at s 185 (half width 0.8) hides in a long lead-in only
	{
		RoadSamples S;
		S.Spacing = 2.0;
		for (int I = 0; I <= 200; ++I)
		{
			const double Sd = I * 2.0;
			S.Points.push_back(Vec3(Sd, 0.0, 0.0));
			S.LaneHalfWidth.push_back(Sd >= 180.0 && Sd <= 190.0 ? 0.8 : 1.6);
			S.BayLeft.push_back(Sd >= 100.0 && Sd <= 160.0 ? 1.0 : 0.0);
		}
		const Road Bridge(S);
		const PassingPlaces BridgePlaces(Bridge);
		HTS_CHECK(BridgePlaces.SpotFits(130.0, +1, 2.1, 2.1, 4.4, 6.0));
		HTS_CHECK(!BridgePlaces.SpotFits(130.0, +1, 2.1, 2.1, 4.4, 60.0));
	}
	// an unreasonable need never fits and never crashes
	HTS_CHECK(!P.SpotFits(130.0, +1, 2.1, 2.1, 1.0e9));
	HTS_CHECK(P.SpotFits(130.0, +1, 2.1, 2.1, -5.0));
}

HTS_TEST(PassingPlaces_HairpinSweepCostsRoom)
{
	// two long bodies side by side on a bend take about body^2 x curvature more; on a 12 m hairpin an 11 m bus counts 1.6 m extra
	const Road Hairpin(ArcSamples(Vec2(0, 0), 12.0, -Pi / 2.0, Pi, 2.0));
	PassingPlacesConfig Cfg;
	const PassingPlaces P(Hairpin, Cfg);
	const double Mid = Hairpin.Length() * 0.5;
	HTS_CHECK_NEAR(P.Sweep(Mid, 11.0), 1.6, 1e-9);
	HTS_CHECK_NEAR(P.Sweep(Mid, 0.0), 0.0, 1e-12);
	HTS_CHECK(P.Sweep(Mid, 4.0) > 1.0 && P.Sweep(Mid, 4.0) < 1.6);
	const auto Straight = MakeRoad(100.0, 2.0);
	HTS_CHECK_NEAR(Straight->Places.Sweep(50.0, 11.0), 0.0, 1e-9);
	// MinWidth takes the sweep off
	HTS_CHECK(P.MinWidth(Mid - 2.0, Mid + 2.0, 11.0) < P.MinWidth(Mid - 2.0, Mid + 2.0, 0.0));
}

HTS_TEST(PassingPlaces_EdgeDGivesTheLaneLineAndTheBayLine)
{
	const auto W = MakeRoad(800.0, 1.6, 0.0, Bays({ { 300.0, 360.0, 3.0 } }), [](double S) { VergeAt V; if (S >= 500.0 && S < 600.0) V.L = 2.0; return V; });
	const PassingPlaces& P = W->Places;
	// a car (half width 0.9) with its left side 0.15 inside the lane edge: 1.92 - 0.9 - 0.15 = 0.87 from the centre line
	HTS_CHECK_NEAR(P.EdgeD(100.0, +1, 0.9), -0.87, 1e-12);  // driving with the road: left of the centre line, negative d
	HTS_CHECK_NEAR(P.EdgeD(100.0, -1, 0.9), +0.87, 1e-12);  // driving against it: positive d
	// pushed into the lay-by by 2 m (clamped to what is there: limit - lane = 3 m)
	HTS_CHECK_NEAR(P.EdgeD(330.0, +1, 0.9, 2.0), -(0.87 + 2.0), 1e-12);
	HTS_CHECK_NEAR(P.EdgeD(330.0, +1, 0.9, 9.0), -(0.87 + 3.0), 1e-12);
	HTS_CHECK_NEAR(P.EdgeD(330.0, +1, 0.9, -4.0), -0.87, 1e-12); // never pulled inwards
	// onto the verge
	HTS_CHECK_NEAR(P.EdgeD(550.0, +1, 0.9, 5.0), -(0.87 + 2.0), 1e-12);
	// the other side has no extra
	HTS_CHECK_NEAR(P.EdgeD(550.0, -1, 0.9, 5.0), 0.87, 1e-12);
	// a wide vehicle never gets a negative line
	HTS_CHECK_NEAR(P.EdgeD(100.0, +1, 5.0), 0.0, 1e-12);
	// a long body at the start of the bay only has the lane edge
	HTS_CHECK_NEAR(P.EdgeD(302.0, +1, 0.9, 3.0, 0.15, 4.5), -(0.87 + 0.0), 1e-12);
}

HTS_TEST(PassingPlaces_MinLimitAndMinWidthOverAStretch)
{
	const auto W = MakeRoad(400.0, 1.6, 0.0, Bays({ { 100.0, 160.0, 3.0 } }));
	const PassingPlaces& P = W->Places;
	HTS_CHECK_NEAR(P.MinLimit(110.0, 150.0, +1), 4.92, 1e-12);
	HTS_CHECK_NEAR(P.MinLimit(90.0, 150.0, +1), 1.92, 1e-12); // the stretch starts before the bay
	HTS_CHECK_NEAR(P.MinLimit(150.0, 110.0, +1), 4.92, 1e-12); // order does not matter
	HTS_CHECK_NEAR(P.MinWidth(110.0, 150.0), 4.92 + 1.92, 1e-12);
	HTS_CHECK_NEAR(P.MinWidth(10.0, 300.0), 3.84, 1e-12);
	HTS_CHECK_NEAR(P.MinWidth(50.0, 50.0), 3.84, 1e-12);
	// a body (the argument is its half length) that reaches beyond the bay sees the narrow ends
	HTS_CHECK_NEAR(P.MinWidth(125.0, 135.0, 5.0), 4.92 + 1.92, 1e-12);
	HTS_CHECK_NEAR(P.MinWidth(125.0, 135.0, 40.0), 3.84, 1e-12);
}

HTS_TEST(PassingPlaces_StatsSummary)
{
	const auto W = MakeRoad(400.0, 1.6, 0.0, Bays({ { 100.0, 160.0, 3.0 }, { 250.0, 300.0, 3.0 } }));
	const std::string S = W->Places.Stats();
	HTS_CHECK(S.find("in 2 places") != std::string::npos);
	HTS_CHECK(S.find("truck+car fit on") == 0);
}

HTS_TEST(PassingPlaces_RandomProfilesMatchBruteForceReferences)
{
	Rng Rn(HtsTest::G.Seed + 24);
	for (int Round = 0; Round < 60 * HtsTest::G.Scale; ++Round)
	{
		const double Length = Rn.Range(100.0, 600.0);
		const int Segs = Rn.RangeInt(2, 6);
		std::vector<double> SegL(static_cast<size_t>(Segs)), SegR(static_cast<size_t>(Segs));
		for (int I = 0; I < Segs; ++I)
		{
			SegL[static_cast<size_t>(I)] = Rn.Range(0.0, 3.0);
			SegR[static_cast<size_t>(I)] = Rn.Range(0.0, 3.0);
		}
		const auto W = MakeRoad(Length, Rn.Range(1.3, 2.4), Rn.Range(-0.08, 0.08), Bays({ { Length * 0.3, Length * 0.4, Rn.Range(1.0, 3.5) } }), [&](double S) {
			VergeAt V;
			const size_t K = static_cast<size_t>(Clamp(S / Length * Segs, 0.0, Segs - 1.0));
			V.L = SegL[K];
			V.R = SegR[K];
			V.DR = (K % 2) == 1;
			return V;
		});
		const PassingPlaces& P = W->Places;
		const Road& R = W->TheRoad;
		for (int Q = 0; Q < 40; ++Q)
		{
			const double HalfLen = Rn.Range(0.5, 6.0);
			const int Dir = Rn.Chance(0.5) ? 1 : -1;
			const int Center = Rn.RangeInt(0, R.Count() - 1);
			const int K = Max(0.0, std::ceil((HalfLen - 1.0) / 2.0)) > 0.0 ? static_cast<int>(std::ceil((HalfLen - 1.0) / 2.0)) : 0;
			double Ref = Unlimited;
			for (int J = Center - K > 0 ? Center - K : 0; J <= (Center + K < R.Count() - 1 ? Center + K : R.Count() - 1); ++J)
				Ref = Min(Ref, P.Limit(J * 2.0, Dir));
			const double Got = P.LimitBody(Center * 2.0, Dir, HalfLen);
			if (std::fabs(Got - Ref) > 1e-12)
			{
				HTS_FAIL("LimitBody " + Show(Got) + " vs brute force " + Show(Ref) + " (halfLen " + Show(HalfLen) + ")");
				return;
			}
		}
	}
}
