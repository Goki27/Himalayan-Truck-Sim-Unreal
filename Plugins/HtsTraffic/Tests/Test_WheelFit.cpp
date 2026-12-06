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

HTS_TEST(Wheels_AWallBesideTheRoadIsNeverGround)
{
	// the producer, 2026-10-28, a hairpin: cars tucked to the edge for the truck stood with their outer wheels on the parapet's top, tilted
	// 35-45 degrees. The parapet stands 0.30 m beyond the road's edge and 0.78-1.03 m high; a car at the brain's edge line has its outer
	// wheels' traces on it. The core knows the road's own height under the car: a trace far off it is a wall, a parapet or the valley beyond
	// the edge, never the road. Car hubs: track 1.4 m, the left side (y < 0) beside the wall.
	const std::vector<Vec3> Hubs = Car();
	for (const double Grade : { 0.0, 0.12, -0.12 })
		for (const double Wall : { 0.78, 0.90, 1.20 })
		{
			WheelFitParams P;
			P.CoreGrade = Grade;
			WheelFitState S;
			std::vector<double> G = Ground(Hubs, 100.0, Grade);
			for (int I = 0; I < 20; ++I) FitWheels(Hubs, G, 100.0, 1.0 / 60.0, P, S); // on the road
			G[0] += Wall; G[2] += Wall;                                                 // pushed sideways: both left wheels over the wall
			for (int I = 0; I < 60; ++I) FitWheels(Hubs, G, 100.0, 1.0 / 60.0, P, S);
			const std::string At = "grade " + Show(Grade) + ", wall " + Show(Wall) + " m: ";
			HTS_CHECK_MSG(std::fabs(S.Roll) < 0.5 * Deg, At + "rolled " + Show(S.Roll / Deg) + " deg");
			HTS_CHECK_MSG(std::fabs(S.Pitch - std::atan(Grade)) < 0.5 * Deg, At + "pitch " + Show(S.Pitch / Deg) + " deg");
			HTS_CHECK_MSG(std::fabs(S.Z - 100.0) < 0.02, At + "the body " + Show((S.Z - 100.0) * 100.0) + " cm off the road");
			HTS_CHECK_MSG(S.Rejected == 2 && S.RejectedHigh > Wall - 0.1, At + Show(S.Rejected) + " wheels not taken, the highest " + Show(S.RejectedHigh) + " m up");
		}
	// first frame already beside the wall (a car spawned there), the grade not given: the traces of the road side and the core's height win
	{
		const WheelFitParams P;
		WheelFitState S;
		std::vector<double> G = Ground(Hubs, 100.0, 0.0);
		G[0] += 0.9; G[2] += 0.9;
		for (int I = 0; I < 30; ++I) FitWheels(Hubs, G, 100.0, 1.0 / 60.0, P, S);
		HTS_CHECK_MSG(std::fabs(S.Roll) < 0.5 * Deg && std::fabs(S.Z - 100.0) < 0.02, "spawned at the wall: roll " + Show(S.Roll / Deg) + " deg, z " + Show(S.Z));
	}
	// the other edge: no wall, the valley 6 m down under the right wheels (a wheel past the edge): not the ground either
	{
		WheelFitParams P;
		P.CoreGrade = 0.0;
		WheelFitState S;
		std::vector<double> G = Ground(Hubs, 100.0, 0.0);
		G[1] -= 6.0; G[3] -= 6.0;
		for (int I = 0; I < 30; ++I) FitWheels(Hubs, G, 100.0, 1.0 / 60.0, P, S);
		HTS_CHECK_MSG(std::fabs(S.Roll) < 0.5 * Deg && std::fabs(S.Z - 100.0) < 0.02, "over the valley: roll " + Show(S.Roll / Deg) + " deg, z " + Show(S.Z));
	}
}

HTS_TEST(Wheels_TheBodyNeverTiltsPastWhatARoadCanBe)
{
	// whatever the traces say (no core height to check them against), a car on a road never rolls more than a road's cross fall and a kerb
	// can tilt it, nor pitches more than the steepest grade
	const std::vector<Vec3> Hubs = Car();
	const WheelFitParams P;
	WheelFitState S;
	std::vector<double> G = Ground(Hubs, 100.0, 0.0);
	G[0] += 1.0; G[2] += 1.0;
	for (int I = 0; I < 60; ++I) FitWheels(Hubs, G, NoValue, 1.0 / 60.0, P, S);
	HTS_CHECK_MSG(std::fabs(S.Roll) <= P.MaxRoll + 1e-9, "rolled " + Show(S.Roll / Deg) + " deg");
	G = Ground(Hubs, 100.0, 1.0); // a 100 % "grade"
	for (int I = 0; I < 60; ++I) FitWheels(Hubs, G, NoValue, 1.0 / 60.0, P, S);
	HTS_CHECK_MSG(std::fabs(S.Pitch) <= P.MaxPitch + 1e-9, "pitched " + Show(S.Pitch / Deg) + " deg");
	HTS_CHECK(P.MaxRoll < 25.0 * Deg && P.MaxRoll > std::atan(0.28) && P.MaxPitch > std::atan(0.28) && P.MaxPitch < 25.0 * Deg); // a 28 % grade still fits, along or across
}

HTS_TEST(Wheels_ACoreHeightOffTheMeshForEveryWheelTrustsTheTraces)
{
	// the core's road height and the road mesh disagree by 0.8 m everywhere (a road re-baked after the graph): every wheel is off the core by
	// the same amount and the four traces lie on one plane. That is the road, not a wall (no car stands with four wheels on a parapet).
	const std::vector<Vec3> Hubs = Car();
	WheelFitParams P;
	P.CoreGrade = 0.0;
	WheelFitState S;
	const std::vector<double> G = Ground(Hubs, 100.8, 0.05, 0.02);
	for (int I = 0; I < 60; ++I) FitWheels(Hubs, G, 100.0, 1.0 / 60.0, P, S);
	HTS_CHECK_MSG(std::fabs(S.Z - 100.8) < 0.02 && std::fabs(S.Pitch - std::atan(0.05)) < 0.3 * Deg, "z " + Show(S.Z) + ", pitch " + Show(S.Pitch / Deg));
	HTS_CHECK(S.Rejected == 0);
}

HTS_TEST(Wheels_BreakingTheWallRule)
{
	const std::vector<Vec3> Hubs = Car();
	WheelFitParams P;
	P.CoreGrade = 0.0;
	// nosed into a wall corner: three wheels traced on its top, the fourth trace missed. Not "the core's height is off": the core stands.
	{
		WheelFitState S;
		std::vector<double> G = Ground(Hubs, 100.0, 0.0);
		for (int I = 0; I < 20; ++I) FitWheels(Hubs, G, 100.0, 1.0 / 60.0, P, S);
		G[0] += 0.9; G[1] += 0.9; G[2] += 0.9; G[3] = NoValue;
		for (int I = 0; I < 60; ++I) FitWheels(Hubs, G, 100.0, 1.0 / 60.0, P, S);
		HTS_CHECK_MSG(std::fabs(S.Z - 100.0) < 0.05 && std::fabs(S.Roll) < 0.5 * Deg && std::fabs(S.Pitch) < 0.5 * Deg, "three on a wall: z " + Show(S.Z) + ", roll " + Show(S.Roll / Deg) + ", pitch " + Show(S.Pitch / Deg));
	}
	// one wheel over the wall (angled in): the other three carry the body level
	{
		WheelFitState S;
		std::vector<double> G = Ground(Hubs, 100.0, 0.0);
		G[0] += 1.0;
		for (int I = 0; I < 60; ++I) FitWheels(Hubs, G, 100.0, 1.0 / 60.0, P, S);
		HTS_CHECK_MSG(std::fabs(S.Roll) < 0.5 * Deg && std::fabs(S.Pitch) < 0.5 * Deg && S.Rejected == 1, "one on a wall: roll " + Show(S.Roll / Deg) + ", pitch " + Show(S.Pitch / Deg));
	}
	// a wall on the left, the valley on the right (a car wider than the road): nothing is road, it holds the core's height level
	{
		WheelFitState S;
		std::vector<double> G = Ground(Hubs, 100.0, 0.0);
		for (int I = 0; I < 20; ++I) FitWheels(Hubs, G, 100.0, 1.0 / 60.0, P, S);
		G[0] += 0.9; G[2] += 0.9; G[1] -= 6.0; G[3] -= 6.0;
		for (int I = 0; I < 120; ++I) FitWheels(Hubs, G, 100.0, 1.0 / 60.0, P, S);
		HTS_CHECK_MSG(std::fabs(S.Z - 100.0) < 0.02 && std::fabs(S.Roll) < 0.5 * Deg, "wall and valley: z " + Show(S.Z) + ", roll " + Show(S.Roll / Deg));
	}
	// a 15 cm kerb under one wheel is still ground (its suspension takes it), and a long lorry's far rear axle on a 12 % grade is road
	{
		WheelFitState S;
		std::vector<double> G = Ground(Hubs, 100.0, 0.0);
		G[0] += 0.15;
		for (int I = 0; I < 30; ++I) FitWheels(Hubs, G, 100.0, 1.0 / 60.0, P, S);
		HTS_CHECK_MSG(S.Rejected == 0 && WorstContactFlat(Hubs, G, S) > -0.012, "kerb: " + Show(S.Rejected) + " rejected, contact " + Show(WorstContactFlat(Hubs, G, S) * 100.0) + " cm");
		const std::vector<Vec3> Lorry{ Vec3(2.0, -1.0, 0.5), Vec3(2.0, 1.0, 0.5), Vec3(-4.5, -1.0, 0.5), Vec3(-4.5, 1.0, 0.5), Vec3(-5.8, -1.0, 0.5), Vec3(-5.8, 1.0, 0.5) };
		WheelFitParams PL;
		PL.CoreGrade = 0.12;
		PL.CoreAtX = 2.0; // the core's height is at the front axle (DriveShown)
		WheelFitState SL;
		const std::vector<double> GL = Ground(Lorry, 50.0, 0.12);
		for (int I = 0; I < 30; ++I) FitWheels(Lorry, GL, 50.0 + 0.12 * 2.0, 1.0 / 60.0, PL, SL);
		HTS_CHECK_MSG(SL.Rejected == 0 && std::fabs(SL.Pitch - std::atan(0.12)) < 0.2 * Deg && std::fabs(SL.Z - 50.0) < 0.01, "lorry: " + Show(SL.Rejected) + " rejected, z " + Show(SL.Z));
	}
}

HTS_TEST(Wheels_TheCoreMetresOffTheMeshStillLetsTheTracesWin)
{
	// regression of the wall rule against Hts.Traffic.TyresOnTheGroundOnFlatAndSteepRoads: the graph and the road mesh disagree by metres in
	// places. Every wheel traced off the core alike on a plane a road can be: the traces win (a bike's two wheels, a van across a 28 % grade)
	for (const double CoreOff : { 1.0, -3.0, 6.0 })
	{
		const std::vector<Vec3> Bike{ Vec3(0.7, 0.0, 0.3), Vec3(-0.7, 0.0, 0.3) };
		WheelFitParams P;
		P.CoreGrade = 0.0;
		WheelFitState S;
		for (int I = 0; I < 30; ++I) FitWheels(Bike, Ground(Bike, 100.0, 0.0), 100.0 + CoreOff, 1.0 / 60.0, P, S);
		HTS_CHECK_MSG(std::fabs(S.Z - 100.0) < 0.01, "bike, core " + Show(CoreOff) + " m off: z " + Show(S.Z));
		const std::vector<Vec3> Van{ Vec3(1.5, -0.85, 0.33), Vec3(1.5, 0.85, 0.33), Vec3(-1.5, -0.85, 0.33), Vec3(-1.5, 0.85, 0.33) };
		WheelFitState SV;
		for (int I = 0; I < 60; ++I) FitWheels(Van, Ground(Van, 100.0, 0.0, 0.28), 100.0 + CoreOff, 1.0 / 60.0, P, SV);
		HTS_CHECK_MSG(std::fabs(SV.Z - 100.0) < 0.01 && std::fabs(SV.Roll - std::atan(-0.28)) < 0.3 * Deg && SV.Rejected == 0,
			"van across 28 %, core " + Show(CoreOff) + " m off: z " + Show(SV.Z) + ", roll " + Show(SV.Roll / Deg) + ", " + Show(SV.Rejected) + " rejected");
	}
	// the core off AND a wall under one side (a double fault): the traces alone still never stand the car on the wall
	{
		const std::vector<Vec3> Hubs = Car();
		WheelFitParams P;
		WheelFitState S;
		std::vector<double> G = Ground(Hubs, 100.0, 0.0);
		G[0] += 0.9; G[2] += 0.9;
		for (int I = 0; I < 60; ++I) FitWheels(Hubs, G, 104.0, 1.0 / 60.0, P, S);
		HTS_CHECK_MSG(std::fabs(S.Roll) < 0.5 * Deg, "core off and a wall: roll " + Show(S.Roll / Deg) + " deg");
		WheelFitState SN;
		for (int I = 0; I < 60; ++I) FitWheels(Hubs, G, NoValue, 1.0 / 60.0, P, SN); // no core height at all: the traces alone, the wall side out
		HTS_CHECK_MSG(std::fabs(SN.Roll) < 0.5 * Deg && std::fabs(SN.Z - 100.0) < 0.02, "no core and a wall: roll " + Show(SN.Roll / Deg) + " deg, z " + Show(SN.Z));
	}
}

HTS_TEST(Wheels_ADipUnderOneWheelDoesNotLeaveItHangingInTheAir)
{
	// producer 6 Dec: a traffic car at the road edge with one tyre in the air. The ground under one wheel is 18 cm lower (a broken edge, a ditch lip):
	// the tyre must follow it down, not hang 10 cm above it
	const std::vector<Vec3> Hubs = Car();
	const WheelFitParams P;
	WheelFitState S;
	std::vector<double> G = Ground(Hubs, 0.0, 0.0);
	for (int I = 0; I < 30; ++I) FitWheels(Hubs, G, 0.0, 1.0 / 60.0, P, S);
	G[1] -= 0.18; G[2] -= 0.18; // the diagonal pair: a twisted ground no plane fits
	for (int I = 0; I < 90; ++I) FitWheels(Hubs, G, 0.0, 1.0 / 60.0, P, S);
	HTS_CHECK_MSG(std::fabs(WorstContactFlat(Hubs, G, S)) < 0.03, "worst contact " + Show(WorstContactFlat(Hubs, G, S) * 100.0) + " cm");
	// and the other tyres stay on their ground too (the body does not tip into the dip)
	HTS_CHECK(std::fabs(S.Pitch) < 6.0 * Deg && std::fabs(S.Roll) < 6.0 * Deg);
}
