#include "HtsTest.h"

#include "HtsWheelFit.h"

#include <cmath>

using namespace Hts;
using HtsTest::Show;

// How a traffic vehicle's wheels move on screen (producer, 2026-10-26: "they move wrongly: tyres not rolling or steering properly"): the
// roll of each wheel by its own radius, the steering from the real turn, the body and the wheels on the ground with a little suspension.

namespace
{
	constexpr double Deg = Pi / 180.0;
	/** A car's four hubs, vehicle frame (x forward, y right, z up), metres; wheelbase 2.4, track 1.4, radius 0.3. */
	std::vector<Vec3> Car() { return { Vec3(1.2, -0.7, 0.3), Vec3(1.2, 0.7, 0.3), Vec3(-1.2, -0.7, 0.3), Vec3(-1.2, 0.7, 0.3) }; }
	/** Ground heights under the hubs of a plane through the car's origin at height Z0 with a grade along x and a cross fall along y. */
	std::vector<double> Ground(const std::vector<Vec3>& Hubs, double Z0, double Grade, double CrossFall = 0.0)
	{
		std::vector<double> Out;
		for (const Vec3& H : Hubs) Out.push_back(Z0 + Grade * H.X + CrossFall * H.Y);
		return Out;
	}
	/** Each tyre against a plane ground z = Z0 + Grade x + Cross y: the hub's distance from it along its normal minus the radius (the hub
	 *  height): 0 = touching, negative = sunk, positive = floating; the worst one. The hub where the fitted body really puts it. */
	double WorstContact(const std::vector<Vec3>& Hubs, const WheelFitState& S, double Z0, double Grade, double Cross = 0.0)
	{
		double Worst = 0.0;
		for (size_t I = 0; I < Hubs.size(); ++I)
		{
			const Vec3 W = WheelHubWorld(Hubs[I], S, I);
			const double Gap = (W.Z - Z0 - Grade * W.X - Cross * W.Y) / std::sqrt(1.0 + Grade * Grade + Cross * Cross) - Hubs[I].Z;
			if (std::fabs(Gap) > std::fabs(Worst)) Worst = Gap;
		}
		return Worst;
	}
	/** The same over flat ground of its own height under each wheel (a stone, a kerb): vertical. */
	double WorstContactFlat(const std::vector<Vec3>& Hubs, const std::vector<double>& G, const WheelFitState& S)
	{
		double Worst = 0.0;
		for (size_t I = 0; I < Hubs.size(); ++I)
		{
			const double Gap = WheelHubWorld(Hubs[I], S, I).Z - Hubs[I].Z - G[I];
			if (std::fabs(Gap) > std::fabs(Worst)) Worst = Gap;
		}
		return Worst;
	}
}

HTS_TEST(Wheels_RollForwardByTheirOwnRadiusAndNotAtAStandstill)
{
	// top of the tyre forward when driving forward: a positive angle about the axle (+y); distance / radius; nothing standing; reverse back
	double A = 0.0;
	A = RollStep(A, 10.0, 0.30, 0.05); // 0.5 m
	HTS_CHECK_NEAR(A, 0.5 / 0.30, 1e-9);
	double B = 0.0;
	B = RollStep(B, 10.0, 0.45, 0.05); // a truck tyre turns slower for the same speed
	HTS_CHECK(B < A && B > 0.0);
	HTS_CHECK_NEAR(RollStep(1.0, 0.0, 0.3, 0.05), 1.0, 1e-12);       // standing: no spin
	HTS_CHECK(RollStep(1.0, -2.0, 0.3, 0.05) < 1.0);                 // reversing: back
	HTS_CHECK_NEAR(RollStep(1.0, 10.0, NoValue, 0.05), 1.0, 1e-12);  // no radius: no spin, never a NaN
	HTS_CHECK_NEAR(RollStep(1.0, 10.0, 0.0, 0.05), 1.0, 1e-12);
	// an hour at 60 km/h: the angle stays within one turn, exactly where the distance puts it
	double H = 0.0;
	for (int I = 0; I < 216000; ++I) H = RollStep(H, 16.6667, 0.3, 1.0 / 60.0);
	HTS_CHECK(H >= 0.0 && H < 2.0 * Pi);
	const double Exact = std::fmod(16.6667 * 3600.0 / 0.3, 2.0 * Pi);
	HTS_CHECK_MSG(std::fabs(H - Exact) < 0.05 || std::fabs(std::fabs(H - Exact) - 2.0 * Pi) < 0.05, "after an hour " + Show(H) + " rad, the distance says " + Show(Exact));
}

HTS_TEST(Wheels_SteerFromTheRealTurnBothWaysAndInReverse)
{
	// a one-track model read backwards: tan(steer) = yaw rate x wheelbase / speed
	const double L = 2.4, Max = 35.0 * Deg;
	const double Right = SteerFromTurn(0.2, 10.0, L, Max); // turning right (heading grows) at 10 m/s
	HTS_CHECK_NEAR(Right, std::atan(0.2 * L / 10.0), 1e-9);
	HTS_CHECK(SteerFromTurn(-0.2, 10.0, L, Max) < 0.0);     // left
	HTS_CHECK_NEAR(SteerFromTurn(-0.2, 10.0, L, Max), -Right, 1e-9);
	// reversing while the heading grows: the front wheels point LEFT (a car backing round turns the other way)
	HTS_CHECK(SteerFromTurn(0.2, -3.0, L, Max) < 0.0);
	HTS_CHECK(SteerFromTurn(-0.2, -3.0, L, Max) > 0.0);
	// the lock: never past the vehicle's own limit, both ways
	HTS_CHECK_NEAR(SteerFromTurn(5.0, 2.0, L, Max), Max, 1e-9);
	HTS_CHECK_NEAR(SteerFromTurn(-5.0, 2.0, L, Max), -Max, 1e-9);
	// standing (a heading change in place is noise, not a turn), no turn, bad numbers: straight
	HTS_CHECK_NEAR(SteerFromTurn(0.3, 0.0, L, Max), 0.0, 1e-12);
	HTS_CHECK_NEAR(SteerFromTurn(0.0, 10.0, L, Max), 0.0, 1e-12);
	HTS_CHECK_NEAR(SteerFromTurn(NoValue, 10.0, L, Max), 0.0, 1e-12);
	HTS_CHECK_NEAR(SteerFromTurn(0.2, 10.0, NoValue, Max), 0.0, 1e-12);
}

HTS_TEST(Wheels_TheBodyLiesOnTheGroundOnFlatAndSteepRoads)
{
	const std::vector<Vec3> Hubs = Car();
	const WheelFitParams P;
	for (const double Grade : { 0.0, 0.12, 0.28, -0.28 })
		for (const double Cross : { 0.0, 0.04 })
		{
			WheelFitState S;
			const std::vector<double> G = Ground(Hubs, 100.0, Grade, Cross);
			for (int I = 0; I < 30; ++I) FitWheels(Hubs, G, 100.0, 1.0 / 60.0, P, S);
			HTS_CHECK_NEAR(S.Pitch, std::atan(Grade), 0.2 * Deg);        // nose up on an uphill grade
			HTS_CHECK_NEAR(S.Roll, std::atan(-Cross), 0.2 * Deg);        // the right side lower (cross fall to the right): roll to the right
			HTS_CHECK_NEAR(S.Z, 100.0, 0.01);
			const double C = WorstContact(Hubs, S, 100.0, Grade, Cross);
			HTS_CHECK_MSG(std::fabs(C) < 0.01, "grade " + Show(Grade) + ", cross fall " + Show(Cross) + ": a tyre " + Show(C * 100.0) + " cm off the ground");
		}
}

HTS_TEST(Wheels_AStepUnderOneWheelIsTakenByItsSuspension)
{
	// a 5 cm stone under the front left: that wheel rises within its travel, the body hardly moves, every tyre stays on the ground
	const std::vector<Vec3> Hubs = Car();
	const WheelFitParams P;
	WheelFitState S;
	std::vector<double> G = Ground(Hubs, 0.0, 0.0);
	for (int I = 0; I < 30; ++I) FitWheels(Hubs, G, 0.0, 1.0 / 60.0, P, S);
	G[0] += 0.05;
	for (int I = 0; I < 30; ++I) FitWheels(Hubs, G, 0.0, 1.0 / 60.0, P, S);
	HTS_CHECK(S.Offset[0] > 0.005 && S.Offset[0] <= P.Travel + 1e-9); // that wheel's suspension takes it (the rest tilts the body a little)
	HTS_CHECK_MSG(std::fabs(WorstContactFlat(Hubs, G, S)) < 0.012, "contact " + Show(WorstContactFlat(Hubs, G, S) * 100.0) + " cm");
	HTS_CHECK(std::fabs(S.Pitch) < 1.5 * Deg && std::fabs(S.Roll) < 1.5 * Deg);
	// a kerb taller than the travel: the travel is used up, the body takes the rest (it never sinks a tyre into the kerb)
	G[0] += 0.35; // 40 cm in all: more than the plane and the travel can take
	for (int I = 0; I < 60; ++I) FitWheels(Hubs, G, 0.0, 1.0 / 60.0, P, S);
	HTS_CHECK(S.Offset[0] >= P.Travel - 0.002); // its travel used up (the diagonal wheel of a four-wheel fit asks the same)
	HTS_CHECK(WorstContactFlat(Hubs, G, S) > -0.012); // never sunk into the kerb
}

HTS_TEST(Wheels_ABumpyRoadDoesNotShakeTheBody)
{
	// the traces under the wheels jitter by 2 cm from frame to frame (the road mesh's triangles): the body's angles stay calm
	const std::vector<Vec3> Hubs = Car();
	const WheelFitParams P;
	WheelFitState S;
	unsigned Seed = 12345;
	const auto Noise = [&Seed]() { Seed = Seed * 1103515245u + 12345u; return ((Seed >> 8) % 2001) / 1000.0 - 1.0; }; // -1 .. 1
	double SumP = 0.0, SumP2 = 0.0, SumR = 0.0, SumR2 = 0.0;
	const int N = 600;
	for (int I = 0; I < N; ++I)
	{
		std::vector<double> G = Ground(Hubs, 0.0, 0.0);
		for (double& Z : G) Z += 0.02 * Noise();
		FitWheels(Hubs, G, 0.0, 1.0 / 60.0, P, S);
		if (I < 60) continue;
		SumP += S.Pitch; SumP2 += S.Pitch * S.Pitch; SumR += S.Roll; SumR2 += S.Roll * S.Roll;
	}
	const double M = N - 60;
	const double SdPitch = std::sqrt(Max(SumP2 / M - Square(SumP / M), 0.0)), SdRoll = std::sqrt(Max(SumR2 / M - Square(SumR / M), 0.0));
	HTS_CHECK_MSG(SdPitch < 0.15 * Deg && SdRoll < 0.25 * Deg, "pitch shakes by " + Show(SdPitch / Deg) + " deg, roll by " + Show(SdRoll / Deg) + " deg");
}

HTS_TEST(Wheels_MissesBikesAndBadNumbers)
{
	const WheelFitParams P;
	// a bike: both hubs on the centre line, no roll to measure (a bike leans, it does not roll on its tyres)
	{
		const std::vector<Vec3> Bike{ Vec3(0.7, 0.0, 0.3), Vec3(-0.7, 0.0, 0.3) };
		WheelFitState S;
		for (int I = 0; I < 20; ++I) FitWheels(Bike, { 10.0 + 0.7 * 0.12, 10.0 - 0.7 * 0.12 }, 10.0, 1.0 / 60.0, P, S);
		HTS_CHECK_NEAR(S.Pitch, std::atan(0.12), 0.2 * Deg);
		HTS_CHECK_NEAR(S.Roll, 0.0, 1e-9);
	}
	// an auto-rickshaw: one front wheel on the centre line, a rear pair
	{
		const std::vector<Vec3> Rick{ Vec3(1.0, 0.0, 0.2), Vec3(-0.9, -0.6, 0.2), Vec3(-0.9, 0.6, 0.2) };
		WheelFitState S;
		const std::vector<double> G = Ground(Rick, 5.0, 0.28, 0.04);
		for (int I = 0; I < 30; ++I) FitWheels(Rick, G, 5.0, 1.0 / 60.0, P, S);
		HTS_CHECK_NEAR(S.Pitch, std::atan(0.28), 0.3 * Deg);
		HTS_CHECK_NEAR(S.Roll, std::atan(-0.04), 0.3 * Deg);
		HTS_CHECK(std::fabs(WorstContact(Rick, S, 5.0, 0.28, 0.04)) < 0.01);
	}
	// one trace missed: the others carry the body; every trace missed: the body holds, then eases to the core's own height
	{
		const std::vector<Vec3> Hubs = Car();
		WheelFitState S;
		std::vector<double> G = Ground(Hubs, 2.0, 0.12);
		for (int I = 0; I < 30; ++I) FitWheels(Hubs, G, 2.0, 1.0 / 60.0, P, S);
		G[1] = NoValue;
		FitWheels(Hubs, G, 2.0, 1.0 / 60.0, P, S);
		HTS_CHECK_NEAR(S.Pitch, std::atan(0.12), 0.3 * Deg);
		const std::vector<double> None(4, NoValue);
		FitWheels(Hubs, None, 1.0, 1.0 / 60.0, P, S);
		HTS_CHECK_NEAR(S.Z, 2.0, 0.1); // held, not dropped a metre in one frame
		for (int I = 0; I < 300; ++I) FitWheels(Hubs, None, 1.0, 1.0 / 60.0, P, S);
		HTS_CHECK_NEAR(S.Z, 1.0, 0.02);
		HTS_CHECK(IsFinite(S.Pitch) && IsFinite(S.Roll));
	}
	// no wheels at all, a NaN core height, a zero time step: nothing breaks
	{
		WheelFitState S;
		FitWheels({}, {}, 3.0, 1.0 / 60.0, P, S);
		HTS_CHECK_NEAR(S.Z, 3.0, 1e-9);
		FitWheels(Car(), Ground(Car(), 3.0, 0.0), NoValue, 0.0, P, S);
		HTS_CHECK(IsFinite(S.Z) && IsFinite(S.Pitch) && IsFinite(S.Roll));
	}
}

HTS_TEST(Wheels_ATyreSmallerThanItsHubIsHighStillTouchesTheRoad)
{
	// the radius measured from a tyre mesh can differ from the height the rig put its hub at (2026-10-26: by up to 0.9 cm across the
	// catalogue): the tyre's own bottom must touch the road, the difference taken by its suspension, not shown as a float or a sink
	const std::vector<Vec3> Hubs = Car(); // hubs 0.30 m up
	const std::vector<double> Radii{ 0.292, 0.292, 0.31, 0.31 };
	const WheelFitParams P;
	for (const double Grade : { 0.0, 0.28 })
	{
		WheelFitState S;
		const std::vector<double> G = Ground(Hubs, 7.0, Grade);
		for (int I = 0; I < 30; ++I) FitWheels(Hubs, G, 7.0, 1.0 / 60.0, P, S, &Radii);
		for (size_t I = 0; I < Hubs.size(); ++I)
		{
			const Vec3 W = WheelHubWorld(Hubs[I], S, I);
			const double Gap = (W.Z - 7.0 - Grade * W.X) / std::sqrt(1.0 + Grade * Grade) - Radii[I];
			HTS_CHECK_MSG(std::fabs(Gap) < 0.005, "grade " + Show(Grade) + ", wheel " + Show(I) + ": " + Show(Gap * 100.0) + " cm off the road");
		}
	}
}

HTS_TEST(WheelFit_TheGroundBetweenTwoTracesIsTheRoadsOwnGrade)
{
	// a far tier-A vehicle traces the road under its wheels every third frame only: in between, the ground is carried on along the grade of
	// its last two traces (the way the wheel was going)
	const double Grade = 0.12;
	const Vec2 P0(0.0, 0.0), P1(0.5, 0.0), P2(0.75, 0.0);
	HTS_CHECK_NEAR(GroundAhead(Grade * P1.X, P1, Grade * P0.X, P0, P2), Grade * P2.X, 1e-9);           // straight up a 12 % grade
	const Vec2 Q0(0.0, 0.0), Q1(0.3, 0.4), Q2(0.6, 0.8);
	HTS_CHECK_NEAR(GroundAhead(-0.28 * 0.5, Q1, 0.0, Q0, Q2), -0.28 * 1.0, 1e-9);                         // down 28 %, diagonally
	HTS_CHECK_NEAR(GroundAhead(2.0, P1, 2.0, P0, P2), 2.0, 1e-9);                                         // flat
	HTS_CHECK_NEAR(GroundAhead(1.0, P0, 0.5, P0, P2), 1.0, 1e-9);                                         // standing (no move to read a grade from): the last trace
	HTS_CHECK_NEAR(GroundAhead(1.0, P1, NoValue, P0, P2), 1.0, 1e-9);                                     // one trace only
	HTS_CHECK(IsNaN(GroundAhead(NoValue, P1, 0.0, P0, P2)));                                              // no trace at all: none
	HTS_CHECK_NEAR(GroundAhead(0.0, P1, -5.0, P0, P2), 0.25 * 1.0, 1e-9);                                // a kerb-size step between traces: carried on at 100 % at most
}
