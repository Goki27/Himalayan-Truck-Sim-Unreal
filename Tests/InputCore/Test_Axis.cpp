#include "HtsTest.h"

#include <cmath>
#include <limits>

#include "Input/Core/HtsInpAxis.h"

using namespace HtsInp;

namespace
{
	constexpr double NaN = std::numeric_limits<double>::quiet_NaN();
	constexpr double Inf = std::numeric_limits<double>::infinity();

	AxisCal Pedal(double Rest, double Floor)
	{
		AxisCal C;
		C.Mode = AxisMode::Pedal;
		C.RawMin = Rest;
		C.RawMax = Floor;
		return C;
	}
}

HTS_TEST(Axis_PedalRunsFromZeroToOne)
{
	const AxisCal C = Pedal(-1.0, 1.0);
	HTS_CHECK_NEAR(Normalise(C, -1.0), 0.0, 1e-12);
	HTS_CHECK_NEAR(Normalise(C, 0.0), 0.5, 1e-12);
	HTS_CHECK_NEAR(Normalise(C, 1.0), 1.0, 1e-12);
	HTS_CHECK_NEAR(Normalise(C, 7.0), 1.0, 1e-12);     // beyond the range is clamped
	HTS_CHECK_NEAR(Normalise(C, -7.0), 0.0, 1e-12);
}

HTS_TEST(Axis_ReversedPedalReadsOneAtRest)
{
	const AxisCal C = Pedal(1.0, -1.0);                // rest reads +1, floor reads -1 (many old pedals)
	HTS_CHECK_NEAR(Normalise(C, 1.0), 0.0, 1e-12);
	HTS_CHECK_NEAR(Normalise(C, -1.0), 1.0, 1e-12);
	HTS_CHECK_NEAR(Normalise(C, 0.0), 0.5, 1e-12);
	AxisCal D = C;
	D.bInvert = true;                                  // the player's inversion flips it back
	HTS_CHECK_NEAR(Normalise(D, 1.0), 1.0, 1e-12);
}

HTS_TEST(Axis_PedalDeadzoneSaturationCurve)
{
	AxisCal C = Pedal(0.0, 1.0);
	C.Deadzone = 0.1;
	HTS_CHECK_NEAR(Normalise(C, 0.05), 0.0, 1e-12);
	HTS_CHECK_NEAR(Normalise(C, 0.1), 0.0, 1e-12);
	HTS_CHECK_NEAR(Normalise(C, 1.0), 1.0, 1e-12);     // the deadzone is taken off, the top stays full
	HTS_CHECK_NEAR(Normalise(C, 0.55), 0.5, 1e-9);
	C.Saturation = 0.9;
	HTS_CHECK_NEAR(Normalise(C, 0.9), 1.0, 1e-9);      // 90 % of the travel is already full
	C.Deadzone = 0.0; C.Saturation = 1.0; C.Curve = 2.0;
	HTS_CHECK_NEAR(Normalise(C, 0.5), 0.25, 1e-12);
	C.Curve = 0.5;
	HTS_CHECK_NEAR(Normalise(C, 0.25), 0.5, 1e-12);
}

HTS_TEST(Axis_WheelIsBipolarWithItsOwnCentre)
{
	AxisCal C;                                         // bipolar, -1..1, centre in the middle
	HTS_CHECK_NEAR(Normalise(C, 0.0), 0.0, 1e-12);
	HTS_CHECK_NEAR(Normalise(C, -1.0), -1.0, 1e-12);
	HTS_CHECK_NEAR(Normalise(C, 1.0), 1.0, 1e-12);
	C.RawCentre = 0.2; C.bCentreSet = true;            // a wheel whose straight-ahead reads 0.2
	HTS_CHECK_NEAR(Normalise(C, 0.2), 0.0, 1e-12);
	HTS_CHECK_NEAR(Normalise(C, 1.0), 1.0, 1e-12);
	HTS_CHECK_NEAR(Normalise(C, -1.0), -1.0, 1e-12);
	HTS_CHECK_NEAR(Normalise(C, 0.6), 0.5, 1e-12);     // half way to the right end
	HTS_CHECK_NEAR(Normalise(C, -0.4), -0.5, 1e-12);   // half way to the left end
}

HTS_TEST(Axis_WheelReversedAndInverted)
{
	AxisCal C;
	C.RawMin = 1.0; C.RawMax = -1.0;                   // the left end reads +1
	HTS_CHECK_NEAR(Normalise(C, 1.0), -1.0, 1e-12);
	HTS_CHECK_NEAR(Normalise(C, -1.0), 1.0, 1e-12);
	HTS_CHECK_NEAR(Normalise(C, 0.5), -0.5, 1e-12);
	C.bInvert = true;
	HTS_CHECK_NEAR(Normalise(C, 1.0), 1.0, 1e-12);
}

HTS_TEST(Axis_WheelDeadzoneAndCurveKeepTheSign)
{
	AxisCal C;
	C.Deadzone = 0.1;
	HTS_CHECK_NEAR(Normalise(C, 0.08), 0.0, 1e-12);
	HTS_CHECK_NEAR(Normalise(C, -0.08), 0.0, 1e-12);
	HTS_CHECK_NEAR(Normalise(C, -1.0), -1.0, 1e-12);
	C.Deadzone = 0.0; C.Curve = 2.0;
	HTS_CHECK_NEAR(Normalise(C, -0.5), -0.25, 1e-12);
	HTS_CHECK_NEAR(Normalise(C, 0.5), 0.25, 1e-12);
}

HTS_TEST(Axis_HostileRawValues)
{
	AxisCal C = Pedal(0.0, 1.0);
	HTS_CHECK_NEAR(Normalise(C, NaN), 0.0, 0.0);
	HTS_CHECK_NEAR(Normalise(C, Inf), 0.0, 0.0);
	HTS_CHECK_NEAR(Normalise(C, -Inf), 0.0, 0.0);
	AxisCal Flat = Pedal(0.3, 0.3);                    // a range with no width: nothing to divide by
	HTS_CHECK_NEAR(Normalise(Flat, 0.3), 0.0, 0.0);
	HTS_CHECK_NEAR(Normalise(Flat, 0.9), 0.0, 0.0);
	AxisCal W; W.RawMin = 0.0; W.RawMax = 0.0;
	HTS_CHECK_NEAR(Normalise(W, 0.5), 0.0, 0.0);
	AxisCal Bad = Pedal(NaN, Inf);
	HTS_CHECK_NEAR(Normalise(Bad, 0.5), 0.0, 0.0);
	AxisCal Out = C;
	Out.Curve = NaN; Out.Deadzone = 9.0; Out.Saturation = -3.0;
	HTS_CHECK(Sanitise(Out));
	HTS_CHECK(Out.Curve == 1.0 && Out.Deadzone == 0.5 && Out.Saturation == 0.5);
	HTS_CHECK(!Sanitise(Out));                         // already clean
	for (double R = -3.0; R <= 3.0; R += 0.01)         // whatever the sample, the output stays inside its range
	{
		const double V = Normalise(Out, R);
		HTS_CHECK(V >= 0.0 && V <= 1.0);
	}
}

HTS_TEST(Axis_FilterHoldsJitterAndNaN)
{
	AxisCal C = Pedal(0.0, 1.0);
	AxisState S;
	HTS_CHECK_NEAR(Apply(C, S, 0.5), 0.5, 1e-12);
	HTS_CHECK_NEAR(Apply(C, S, 0.5005), 0.5, 1e-12);   // jitter of half a thousandth: held
	HTS_CHECK_NEAR(Apply(C, S, 0.4995), 0.5, 1e-12);
	HTS_CHECK_NEAR(Apply(C, S, 0.52), 0.52, 1e-12);    // a real move passes
	HTS_CHECK_NEAR(Apply(C, S, NaN), 0.52, 1e-12);     // a bad sample keeps the output
	HTS_CHECK_EQ(S.BadFrames, 1);
	HTS_CHECK_NEAR(Apply(C, S, Inf), 0.52, 1e-12);
	HTS_CHECK_EQ(S.BadFrames, 2);
	HTS_CHECK_NEAR(Apply(C, S, 0.6), 0.6, 1e-12);
	HTS_CHECK_EQ(S.BadFrames, 0);
	HTS_CHECK_NEAR(Apply(C, S, 0.0003), 0.0, 1e-12);   // the pedal comes fully up: the end is reached, not held at 0.0015 away
	HTS_CHECK_NEAR(Apply(C, S, 0.9995), 1.0, 1e-12);
}

HTS_TEST(Axis_FilterBadFirstSampleGivesZero)
{
	AxisState S;
	HTS_CHECK_NEAR(Apply(Pedal(0.0, 1.0), S, NaN), 0.0, 0.0);
	HTS_CHECK(!S.bValid);
}

HTS_TEST(Axis_LearnerFindsTheTravelOfAWheel)
{
	RangeLearner L;
	L.Begin();
	HTS_CHECK(!L.Moved());
	for (double V : { 0.02, 0.0, -0.3, -0.7, -0.95, -0.95, -0.6, 0.0, 0.5, 0.97, 0.97, 0.3, 0.01 }) L.Observe(V);
	AxisCal Out;
	HTS_REQUIRE(L.Result(AxisCal(), Out));
	HTS_CHECK_NEAR(Out.RawMin, -0.95, 1e-12);
	HTS_CHECK_NEAR(Out.RawMax, 0.97, 1e-12);
	HTS_CHECK(Out.bCentreSet);
	HTS_CHECK_NEAR(Out.RawCentre, 0.02, 1e-12);        // the first sample, in the middle of the travel
}

HTS_TEST(Axis_LearnerIgnoresOneFrameGlitch)
{
	RangeLearner L;
	L.Begin();
	for (double V : { 0.0, 0.2, -1.0, 0.25, 0.5, 0.9, 1.0, 0.3, 0.3 }) L.Observe(V);   // a lone -1.0 and a lone 1.0 (a spike of a worn pot)
	AxisCal Out;
	HTS_REQUIRE(L.Result(AxisCal(), Out));
	HTS_CHECK(Out.RawMin > -0.5);                      // the glitch did not stretch the range down to -1
	HTS_CHECK(Out.RawMax < 1.0);                       // nor up
	HTS_CHECK_NEAR(Out.RawMax, 0.9, 1e-12);
}

HTS_TEST(Axis_LearnerPedalReversedByItself)
{
	RangeLearner L;
	L.Begin();
	for (double V : { 1.0, 1.0, 0.8, 0.2, -0.9, -1.0, -1.0, -0.5, 0.6, 1.0 }) L.Observe(V);   // the pedal reads +1 at rest
	AxisCal Base; Base.Mode = AxisMode::Pedal;
	AxisCal Out;
	HTS_REQUIRE(L.Result(Base, Out));
	HTS_CHECK_NEAR(Out.RawMin, 1.0, 1e-12);            // released end = the first sample
	HTS_CHECK_NEAR(Out.RawMax, -1.0, 1e-12);
	HTS_CHECK_NEAR(Normalise(Out, 1.0), 0.0, 1e-12);
	HTS_CHECK_NEAR(Normalise(Out, -1.0), 1.0, 1e-12);
}

HTS_TEST(Axis_LearnerRefusesAnAxisThatDidNotMove)
{
	RangeLearner L;
	L.Begin();
	for (int I = 0; I < 200; ++I) L.Observe(0.5 + (I % 2) * 0.01);
	AxisCal Out; Out.RawMin = 42.0;
	HTS_CHECK(!L.Result(AxisCal(), Out));
	HTS_CHECK_NEAR(Out.RawMin, 42.0, 0.0);             // untouched
	L.Begin();
	L.Observe(NaN); L.Observe(Inf);
	HTS_CHECK_EQ(L.Samples(), 0);
	HTS_CHECK(!L.Result(AxisCal(), Out));
}

HTS_TEST(Axis_LearnedWheelWithOffCentreStartKeepsMiddleCentre)
{
	RangeLearner L;
	L.Begin();
	for (double V : { 0.8, 0.8, 0.9, 0.95, 0.95, -1.0, -1.0, 0.0 }) L.Observe(V);   // the player started with the wheel turned right: that is not the centre
	AxisCal Out;
	HTS_REQUIRE(L.Result(AxisCal(), Out));
	HTS_CHECK(!Out.bCentreSet);
}

HTS_TEST(Axis_CombinedPedalsSplit)
{
	PedalPair P = SplitCombined(0.0, true);
	HTS_CHECK_NEAR(P.Throttle, 0.0, 0.0);
	HTS_CHECK_NEAR(P.Brake, 0.0, 0.0);
	P = SplitCombined(0.6, true);
	HTS_CHECK_NEAR(P.Throttle, 0.6, 1e-12);
	HTS_CHECK_NEAR(P.Brake, 0.0, 0.0);
	P = SplitCombined(-0.4, true);
	HTS_CHECK_NEAR(P.Throttle, 0.0, 0.0);
	HTS_CHECK_NEAR(P.Brake, 0.4, 1e-12);
	P = SplitCombined(-0.4, false);                    // the other way round
	HTS_CHECK_NEAR(P.Throttle, 0.4, 1e-12);
	P = SplitCombined(NaN, true);
	HTS_CHECK(P.Throttle == 0.0 && P.Brake == 0.0);
}

HTS_TEST(Axis_RandomisedNeverLeavesItsRange)
{
	uint64_t Rng = HtsTest::G.Seed;
	auto Next = [&]() { Rng = Rng * 6364136223846793005ULL + 1442695040888963407ULL; return static_cast<double>(Rng >> 11) / 9007199254740992.0; };
	for (int I = 0; I < 2000 * HtsTest::G.Scale; ++I)
	{
		AxisCal C;
		C.Mode = Next() < 0.5 ? AxisMode::Pedal : AxisMode::Bipolar;
		C.RawMin = Next() * 4 - 2; C.RawMax = Next() * 4 - 2; C.RawCentre = Next() * 4 - 2; C.bCentreSet = Next() < 0.5;
		C.Deadzone = Next() * 0.7 - 0.1; C.Saturation = Next() * 2; C.Curve = Next() * 5 - 1; C.bInvert = Next() < 0.5;
		Sanitise(C);
		AxisState S;
		for (int K = 0; K < 20; ++K)
		{
			const double Raw = Next() < 0.1 ? NaN : Next() * 6 - 3;
			const double V = Apply(C, S, Raw);
			HTS_CHECK(std::isfinite(V));
			HTS_CHECK(C.Mode == AxisMode::Pedal ? (V >= 0.0 && V <= 1.0) : (V >= -1.0 && V <= 1.0));
		}
	}
}
