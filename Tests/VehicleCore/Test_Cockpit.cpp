// The cockpit view (Vehicle/Core/HtsVehCockpit.h). Producer hand test 2026-10-27: the cab view (key 1) is "very bad, it should be like ETS": the eye sits where a driver's head is (behind the steering wheel, on the
// wheel's side: right-hand drive follows the wheel), a real field of view, a gentle head bob from the body motion, and when the driver looks DOWN the head lifts and leans forward (8-12 cm up, 5-8 cm forward)
// so the instruments and the hand controls come into view. Pure logic, no Unreal.
#include "HtsTest.h"
#include "Vehicle/Core/HtsVehCockpit.h"
#include "Vehicle/Core/HtsVehFeel.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

using namespace HtsVeh;
using namespace HtsVeh::Cockpit;

namespace
{
	const double Nan = std::nan("");
	const double kPi = 3.14159265358979323846;
}

HTS_TEST(Cockpit_Eye_Sits_Behind_The_Wheel_On_The_Wheels_Side)
{
	// D-COCK1 (producer 1 Nov: "here I don't get much idea of the road"): the eye is a seated head behind the hub, the model's own driver eye (Kraz250 Loc_CamEye: 0.43 m behind, 0.42 m above its hub)
	HTS_CHECK(EyeBehindHubM >= 0.40 && EyeBehindHubM <= 0.50);
	HTS_CHECK(EyeAboveHubM >= 0.38 && EyeAboveHubM <= 0.46);
	const Vec3 Left = EyeFromWheel(Vec3{ 2.4, -0.55, 1.9 }, Vec3{ 1, 0, 0 });
	HTS_CHECK_NEAR(Left.X, 2.4 - EyeBehindHubM, 1e-12);
	HTS_CHECK_NEAR(Left.Y, -0.55, 1e-12);                                // left-hand drive: the eye is on the left
	HTS_CHECK_NEAR(Left.Z, 1.9 + EyeAboveHubM, 1e-12);
	const Vec3 Right = EyeFromWheel(Vec3{ 2.4, 0.55, 1.9 }, Vec3{ 1, 0, 0 });
	HTS_CHECK_NEAR(Right.Y, 0.55, 1e-12);                                // right-hand drive (an Indian truck): the eye is on the right, nothing else to set
	// a tilted column (the Yak's wheel: 49 degrees): the same seated head, the tilt changes nothing (the old rule went 0.93 m back ALONG the column and then lowered the eye to frame the hub)
	const double T = 49.0 * kPi / 180.0;
	const Vec3 Tilt = EyeFromWheel(Vec3{ 2.4, 0.55, 1.9 }, Vec3{ std::cos(T), 0, -std::sin(T) });
	HTS_CHECK_NEAR(Tilt.X, 2.4 - EyeBehindHubM, 1e-12);
	HTS_CHECK_NEAR(Tilt.Z, 1.9 + EyeAboveHubM, 1e-12);
	// a column turned a little sideways: the eye goes back along it (the head faces the wheel)
	const Vec3 Yawed = EyeFromWheel(Vec3{ 2.4, 0.55, 1.9 }, Vec3{ std::cos(5.0 * kPi / 180.0), std::sin(5.0 * kPi / 180.0), -0.8 });
	HTS_CHECK_NEAR(std::hypot(Yawed.X - 2.4, Yawed.Y - 0.55), EyeBehindHubM, 1e-9);
	HTS_CHECK(Yawed.Y < 0.55);
	// an axis that is not usable (zero, NaN, pointing up or down) falls back to straight ahead
	for (const Vec3& A : { Vec3{ 0, 0, 0 }, Vec3{ Nan, 0, 0 }, Vec3{ 0, 0, 1 }, Vec3{ 0, 0, -1 } })
	{
		const Vec3 E = EyeFromWheel(Vec3{ 2.4, 0.55, 1.9 }, A);
		HTS_CHECK_NEAR(E.X, 2.4 - EyeBehindHubM, 1e-12);
		HTS_CHECK_NEAR(E.Z, 1.9 + EyeAboveHubM, 1e-12);
	}
	// the Yak (log of 30 Oct: hub (2.48 0.55 2.03), column (0.65 0 -0.76)): the eye lands on the model's own driver eye, mirrored to the right seat (2.05 0.55 2.45), within 3 cm
	const Vec3 Yak = EyeFromWheel(Vec3{ 2.48, 0.55, 2.03 }, Vec3{ 0.65, 0.0, -0.76 });
	HTS_CHECK(std::fabs(Yak.X - 2.05) < 0.03 && std::fabs(Yak.Y - 0.55) < 1e-9 && std::fabs(Yak.Z - 2.45) < 0.03);
	// a wheel position that is not a number gives no eye (the caller keeps the data asset's eye)
	HTS_CHECK(!EyeIsPlausible(EyeFromWheel(Vec3{ Nan, 0, 0 }, Vec3{ 1, 0, 0 }), Vec3{ 2, -0.5, 2.4 }));
}

HTS_TEST(Cockpit_Derived_Eye_Is_Only_Used_When_It_Is_Near_The_Authored_One)
{
	const Vec3 Def{ 2.05, -0.549, 2.45 };
	HTS_CHECK(EyeIsPlausible(Vec3{ 1.8, -0.55, 2.5 }, Def));
	HTS_CHECK(!EyeIsPlausible(Vec3{ 5.0, -0.55, 2.5 }, Def));            // the wheel mesh is something else (a gauge, a wrong bounds): keep the authored eye
	HTS_CHECK(!EyeIsPlausible(Vec3{ 1.8, Nan, 2.5 }, Def));
	HTS_CHECK(!EyeIsPlausible(Vec3{ 1.8, -0.55, 2.5 }, Vec3{ Nan, 0, 0 }));
}

HTS_TEST(Cockpit_Look_Down_Lifts_And_Leans_The_Head_Within_ETS_Numbers)
{
	HTS_CHECK(LookDownLift(0.0).UpM == 0.0 && LookDownLift(0.0).FwdM == 0.0);
	HTS_CHECK(LookDownLift(-2.0).UpM == 0.0);                            // a dead zone: looking straight ahead never moves the head
	HTS_CHECK(LookDownLift(25.0).UpM == 0.0);                            // looking up: nothing
	const Lift Full = LookDownLift(-30.0);
	HTS_CHECK(Full.UpM >= 0.08 && Full.UpM <= 0.12);                     // 8-12 cm up
	HTS_CHECK(Full.FwdM >= 0.05 && Full.FwdM <= 0.08);                   // 5-8 cm forward
	HTS_CHECK(LookDownLift(-90.0).UpM == Full.UpM);                      // no further
	double Prev = 0.0;
	for (double P = 0.0; P >= -40.0; P -= 0.5)                           // monotonic, smooth (no step bigger than 8 mm per half degree)
	{
		const Lift L = LookDownLift(P);
		HTS_CHECK(L.UpM >= Prev - 1e-12 && L.UpM - Prev < 0.008);
		Prev = L.UpM;
	}
	HTS_CHECK(LookDownLift(Nan).UpM == 0.0 && LookDownLift(Nan).FwdM == 0.0);
}

HTS_TEST(Cockpit_Head_Lift_Is_Smoothed_Without_Overshoot_And_Does_Not_Depend_On_The_Frame_Rate)
{
	auto Run = [](double Hz, double Seconds)
	{
		HeadLift H;
		Lift L;
		const int N = static_cast<int>(Seconds * Hz + 0.5);
		for (int I = 0; I < N; ++I) { L = H.Update(-30.0, 1.0 / Hz); HTS_CHECK(L.UpM <= LookDownLift(-30.0).UpM + 1e-12); }
		return L.UpM;
	};
	HTS_CHECK_NEAR(Run(60.0, 0.5), Run(144.0, 0.5), 1e-9);               // exact exponential smoothing
	HTS_CHECK(Run(60.0, 0.1) > 0.3 * LookDownLift(-30.0).UpM);           // it moves at once ...
	HTS_CHECK(Run(60.0, 0.1) < 0.9 * LookDownLift(-30.0).UpM);           // ... and not in one frame
	HTS_CHECK(Run(60.0, 1.0) > 0.99 * LookDownLift(-30.0).UpM);
	HeadLift H;
	for (int I = 0; I < 120; ++I) H.Update(-30.0, 1.0 / 60.0);
	double Prev = 1.0;
	for (int I = 0; I < 120; ++I) { const double U = H.Update(0.0, 1.0 / 60.0).UpM; HTS_CHECK(U <= Prev + 1e-12 && U >= 0.0); Prev = U; }       // back down: falls, never below zero
	HTS_CHECK(Prev < 0.002);
	const Lift Bad = H.Update(-30.0, Nan);
	HTS_CHECK(std::isfinite(Bad.UpM));
	HTS_CHECK(std::isfinite(H.Update(-30.0, -1.0).UpM));
	HTS_CHECK(std::isfinite(H.Update(-30.0, 100.0).UpM));
}

HTS_TEST(Cockpit_Head_Bob_Leans_Against_The_Acceleration_Gently_And_Is_Bounded)
{
	HeadBob B;
	for (int I = 0; I < 300; ++I) { const Vec3 O = B.Update(0.0, 0.0, 1.0 / 60.0); HTS_CHECK(O.X == 0.0 && O.Y == 0.0 && O.Z == 0.0); }
	HeadBob F;
	Vec3 O;
	for (int I = 0; I < 300; ++I) O = F.Update(5.0, 0.0, 1.0 / 60.0);       // pulling away: the head goes back
	HTS_CHECK(O.X < -0.012 && O.X > -0.03);
	HTS_CHECK_NEAR(O.Y, 0.0, 1e-9);
	HeadBob C;
	for (int I = 0; I < 300; ++I) O = C.Update(0.0, 4.0, 1.0 / 60.0);       // a right turn (acceleration to the right): the head goes left
	HTS_CHECK(O.Y < -0.01 && O.Y > -0.03);
	// a crash: bounded
	HeadBob Hit;
	double Max = 0.0;
	for (int I = 0; I < 120; ++I) { const Vec3 P = Hit.Update(-400.0, 300.0, 1.0 / 60.0); Max = std::fmax(Max, std::fmax(std::fabs(P.X), std::fabs(P.Y))); }
	HTS_CHECK(Max <= MaxBobM * 1.5);
	// an impulse, then calm: it settles
	HeadBob S;
	for (int I = 0; I < 30; ++I) S.Update(8.0, 3.0, 1.0 / 60.0);
	for (int I = 0; I < 480; ++I) O = S.Update(0.0, 0.0, 1.0 / 60.0);
	HTS_CHECK(std::fabs(O.X) < 1e-4 && std::fabs(O.Y) < 1e-4);
	// the same pulse at two frame rates: the same head within 2 mm
	auto Pulse = [](double Hz)
	{
		HeadBob H; Vec3 P;
		const int N = static_cast<int>(1.5 * Hz + 0.5);
		for (int I = 0; I < N; ++I) P = H.Update(I < 0.4 * Hz ? 6.0 : 0.0, 0.0, 1.0 / Hz);
		return P.X;
	};
	HTS_CHECK_NEAR(Pulse(60.0), Pulse(144.0), 0.002);
	HTS_CHECK_NEAR(Pulse(30.0), Pulse(144.0), 0.003);
	// bad numbers change nothing
	HeadBob N;
	N.Update(5.0, 5.0, 1.0 / 60.0);
	const Vec3 Before = N.Update(5.0, 5.0, 1.0 / 60.0);
	const Vec3 After = N.Update(Nan, Nan, 1.0 / 60.0);
	HTS_CHECK(std::isfinite(After.X) && std::isfinite(After.Y));
	HTS_CHECK_NEAR(After.X, Before.X, 0.01);
	HTS_CHECK(std::isfinite(N.Update(1.0, 1.0, Nan).X));
}

// ---- the needles of the cab's own gauges (QA 2026-10-27: the overlay dials were drawn over them; in the cab view the model's needles must move) ----

HTS_TEST(Cockpit_Needle_Angle_Follows_The_Value_Within_Its_Dial)
{
	// the rule of Docs/TRUCK_GAUGES.md: angle = sweep * clamp01((value - min) / (max - min)), the rest pose (as imported) is the value min
	HTS_CHECK_NEAR(NeedleAngleDeg(0.0, 0.0, 120.0, 245.8), 0.0, 1e-12);
	HTS_CHECK_NEAR(NeedleAngleDeg(60.0, 0.0, 120.0, 245.8), 122.9, 1e-9);
	HTS_CHECK_NEAR(NeedleAngleDeg(120.0, 0.0, 120.0, 245.8), 245.8, 1e-9);
	HTS_CHECK_NEAR(NeedleAngleDeg(500.0, 0.0, 120.0, 245.8), 245.8, 1e-9);           // past the end of the dial the needle stops
	HTS_CHECK_NEAR(NeedleAngleDeg(-20.0, 0.0, 120.0, 245.8), 0.0, 1e-12);            // below the start too
	HTS_CHECK_NEAR(NeedleAngleDeg(61.1, 61.1, 120.0, 68.46), 0.0, 1e-12);            // a dial that starts at 61.1 (Markhor coolant): rest at min
	HTS_CHECK_NEAR(NeedleAngleDeg(1250.0, 0.0, 2500.0, -95.2), -47.6, 1e-9);         // the CT680 tachometer turns counter-clockwise: a negative sweep
	HTS_CHECK_NEAR(NeedleAngleDeg(Nan, 0.0, 120.0, 245.8), 0.0, 1e-12);              // bad numbers: the rest pose
	HTS_CHECK_NEAR(NeedleAngleDeg(10.0, 50.0, 50.0, 245.8), 0.0, 1e-12);
	HTS_CHECK_NEAR(NeedleAngleDeg(10.0, 60.0, 50.0, 245.8), 0.0, 1e-12);
	HTS_CHECK_NEAR(NeedleAngleDeg(10.0, Nan, 50.0, 245.8), 0.0, 1e-12);
	HTS_CHECK_NEAR(NeedleAngleDeg(10.0, 0.0, 50.0, Nan), 0.0, 1e-12);
}

HTS_TEST(Cockpit_Gauge_Sources_Have_Names_And_An_Unknown_One_Is_Left_At_Rest)
{
	HTS_CHECK(GaugeSourceFromName("speed_kmh") == GaugeSource::Speed);
	HTS_CHECK(GaugeSourceFromName("rpm") == GaugeSource::Rpm);
	HTS_CHECK(GaugeSourceFromName("air_bar") == GaugeSource::Air);
	HTS_CHECK(GaugeSourceFromName("fuel_frac") == GaugeSource::Fuel);
	HTS_CHECK(GaugeSourceFromName("coolant_c") == GaugeSource::Coolant);
	HTS_CHECK(GaugeSourceFromName("oil_bar") == GaugeSource::Oil);
	HTS_CHECK(GaugeSourceFromName("volts") == GaugeSource::Volts);
	HTS_CHECK(GaugeSourceFromName("") == GaugeSource::None);
	HTS_CHECK(GaugeSourceFromName("SPEED_KMH") == GaugeSource::None);                // exact names: the data file is ours
	HTS_CHECK(GaugeSourceFromName("banana") == GaugeSource::None);
}

// ---- the steering wheel's true axis and hub (producer 2026-10-27: "see how the handle acts": the wheel swung instead of spinning; the old axis was the thinnest side of the mesh's bounding box, which is only the
// column when the wheel stands square in the mesh, and the cab's wheel is tilted) ----

#include <random>

namespace
{
	// a wheel: a rim of radius R (ring of points), three spokes, a hub, in a plane with the normal N through C
	std::vector<Vec3> MakeWheel(const Vec3& C, const Vec3& N, double R, int Rim = 96, double Noise = 0.0, unsigned Seed = 1)
	{
		// an orthonormal basis of the plane
		const double L = std::sqrt(N.X * N.X + N.Y * N.Y + N.Z * N.Z);
		const Vec3 Nn{ N.X / L, N.Y / L, N.Z / L };
		Vec3 A = std::fabs(Nn.Z) < 0.9 ? Vec3{ 0, 0, 1 } : Vec3{ 1, 0, 0 };
		Vec3 U{ A.Y * Nn.Z - A.Z * Nn.Y, A.Z * Nn.X - A.X * Nn.Z, A.X * Nn.Y - A.Y * Nn.X };
		const double UL = std::sqrt(U.X * U.X + U.Y * U.Y + U.Z * U.Z);
		U = Vec3{ U.X / UL, U.Y / UL, U.Z / UL };
		const Vec3 V{ Nn.Y * U.Z - Nn.Z * U.Y, Nn.Z * U.X - Nn.X * U.Z, Nn.X * U.Y - Nn.Y * U.X };
		std::mt19937 Rng(Seed);
		std::uniform_real_distribution<double> J(-Noise, Noise);
		std::vector<Vec3> P;
		auto Add = [&](double X, double Y, double Z) { P.push_back(Vec3{ C.X + U.X * X + V.X * Y + Nn.X * Z + J(Rng), C.Y + U.Y * X + V.Y * Y + Nn.Y * Z + J(Rng), C.Z + U.Z * X + V.Z * Y + Nn.Z * Z + J(Rng) }); };
		for (int I = 0; I < Rim; ++I) { const double T = 2.0 * 3.14159265358979323846 * I / Rim; Add(R * std::cos(T), R * std::sin(T), (I % 2) ? 0.012 : -0.012); }        // the rim is a tube: a little thickness
		for (int S = 0; S < 3; ++S) for (int K = 1; K <= 8; ++K) { const double T = 2.0 * 3.14159265358979323846 * S / 3.0; Add(R * K / 8.0 * std::cos(T), R * K / 8.0 * std::sin(T), 0.0); }
		Add(0, 0, 0.04); Add(0, 0, -0.01);                                                  // the hub bulges toward the driver
		return P;
	}
	double Angle(const Vec3& A, const Vec3& B)
	{
		const double Dot = std::fabs(A.X * B.X + A.Y * B.Y + A.Z * B.Z) / (std::sqrt(A.X * A.X + A.Y * A.Y + A.Z * A.Z) * std::sqrt(B.X * B.X + B.Y * B.Y + B.Z * B.Z));
		return std::acos(std::fmin(1.0, Dot)) * 180.0 / 3.14159265358979323846;
	}
}

HTS_TEST(Cockpit_Wheel_Fit_Finds_The_Tilted_Column_Axis_And_The_Hub)
{
	// the cab's wheel: tilted 30 degrees from the vertical toward the driver, centred somewhere off the origin
	const double T = 30.0 * 3.14159265358979323846 / 180.0;
	const Vec3 N{ std::cos(T), 0.0, -std::sin(T) };                                  // the column direction, forward and down
	const Vec3 C{ 2.4, -0.55, 1.85 };
	DiscFit F = FitDisc(MakeWheel(C, N, 0.26));
	HTS_REQUIRE(F.bOk);
	HTS_CHECK(Angle(F.Normal, N) < 1.0);                                              // the axis within one degree
	HTS_CHECK_NEAR(F.Centre.X, C.X, 0.02); HTS_CHECK_NEAR(F.Centre.Y, C.Y, 0.02); HTS_CHECK_NEAR(F.Centre.Z, C.Z, 0.02);
	// a wheel that is tilted about two axes, and with the mesh noise of a real model (a centimetre)
	for (const Vec3& N2 : { Vec3{ 0.8, 0.3, -0.5 }, Vec3{ 0.2, -0.4, 0.9 }, Vec3{ 1.0, 0.0, 0.0 }, Vec3{ 0.0, 0.0, 1.0 }, Vec3{ 0.5, 0.5, 0.7 } })
	{
		const DiscFit G = FitDisc(MakeWheel(Vec3{ -1.0, 3.0, 0.5 }, N2, 0.25, 96, 0.004, 7));
		HTS_REQUIRE(G.bOk);
		HTS_CHECK(Angle(G.Normal, N2) < 2.0);
		HTS_CHECK_NEAR(G.Centre.X, -1.0, 0.03); HTS_CHECK_NEAR(G.Centre.Y, 3.0, 0.03); HTS_CHECK_NEAR(G.Centre.Z, 0.5, 0.03);
	}
	// the old way (the thinnest side of the axis-aligned box) is off by the tilt: the very thing this fixes
	const std::vector<Vec3> W = MakeWheel(C, N, 0.26);
	double Lo[3] = { 1e9, 1e9, 1e9 }, Hi[3] = { -1e9, -1e9, -1e9 };
	for (const Vec3& P : W) { Lo[0] = std::fmin(Lo[0], P.X); Hi[0] = std::fmax(Hi[0], P.X); Lo[1] = std::fmin(Lo[1], P.Y); Hi[1] = std::fmax(Hi[1], P.Y); Lo[2] = std::fmin(Lo[2], P.Z); Hi[2] = std::fmax(Hi[2], P.Z); }
	int Thin = 0;
	for (int K = 1; K < 3; ++K) if (Hi[K] - Lo[K] < Hi[Thin] - Lo[Thin]) Thin = K;
	const Vec3 Box{ Thin == 0 ? 1.0 : 0.0, Thin == 1 ? 1.0 : 0.0, Thin == 2 ? 1.0 : 0.0 };
	HTS_CHECK(Angle(Box, N) > 10.0);
}

HTS_TEST(Cockpit_Wheel_Fit_Refuses_What_Is_No_Disc)
{
	HTS_CHECK(!FitDisc({}).bOk);
	HTS_CHECK(!FitDisc({ Vec3{ 0, 0, 0 }, Vec3{ 1, 0, 0 }, Vec3{ 2, 0, 0 } }).bOk);                                   // too few points
	std::vector<Vec3> Line;
	for (int I = 0; I < 50; ++I) Line.push_back(Vec3{ I * 0.01, 0.0, 0.0 });
	HTS_CHECK(!FitDisc(Line).bOk);                                                                                    // a line has no plane
	std::vector<Vec3> Ball;
	std::mt19937 Rng(3);
	std::uniform_real_distribution<double> U(-0.2, 0.2);
	for (int I = 0; I < 200; ++I) Ball.push_back(Vec3{ U(Rng), U(Rng), U(Rng) });
	HTS_CHECK(!FitDisc(Ball).bOk);                                                                                    // a ball is not a disc (no thin direction)
	std::vector<Vec3> Bad = MakeWheel(Vec3{ 0, 0, 0 }, Vec3{ 1, 0, 0 }, 0.25);
	Bad[5].X = Nan;
	HTS_CHECK(!FitDisc(Bad).bOk);
	// the fit does not depend on the order of the points
	std::vector<Vec3> W = MakeWheel(Vec3{ 1, 2, 3 }, Vec3{ 0.3, 0.2, 0.9 }, 0.25);
	const DiscFit A = FitDisc(W);
	std::reverse(W.begin(), W.end());
	const DiscFit B = FitDisc(W);
	HTS_REQUIRE(A.bOk && B.bOk);
	HTS_CHECK(Angle(A.Normal, B.Normal) < 1e-6);
	HTS_CHECK_NEAR(A.Centre.X, B.Centre.X, 1e-9);
}

HTS_TEST(Cockpit_Wheel_Angle_Lock_To_Lock_Direction_And_Sign)
{
	// 450 degrees each way at the full lock of 36 degrees: 900 lock to lock (the head asked for 540-900), the sense pinned by Test_Feel
	const double Deg = 3.14159265358979323846 / 180.0;
	HTS_CHECK_NEAR(SteeringWheelAngle(36.0 * Deg) / Deg, -450.0, 1e-6);
	HTS_CHECK_NEAR(SteeringWheelAngle(-36.0 * Deg) / Deg, 450.0, 1e-6);
	HTS_CHECK_NEAR(SteeringWheelAngle(18.0 * Deg) / Deg, -225.0, 1e-6);               // linear
	HTS_CHECK_NEAR(SteeringWheelAngle(0.0), 0.0, 1e-12);
	HTS_CHECK(std::fabs(SteeringWheelAngle(1.0)) / Deg <= 450.0 + 1e-6);               // never past the stops
	HTS_CHECK(TurnsDriverWheel(-450.0 * Deg) == WheelTurn::Clockwise);                 // a right turn: clockwise for the driver
	HTS_CHECK(TurnsDriverWheel(+450.0 * Deg) == WheelTurn::CounterClockwise);
	HTS_CHECK(TurnsDriverWheel(0.0) == WheelTurn::None);
}

// ---- the composition of the cab view (producer: "the cockpit looks too low": the horizon about the upper third, the wheel rim in the lower third, like ETS) ----

HTS_TEST(Cockpit_Composition_Horizon_High_Hub_And_Upper_Half_Of_The_Wheel_In_View)
{
	// D-COCK1: the picture is for the road. Before: pitch -8, the eye 0.93 m back along the column and lowered to frame the hub at 93 %: the dash, the wiper and the wheel took the lower 41 % (producer's shot (b)).
	// Now the head looks 5 degrees down: the horizon at 40-45 % of the height, the top of the wheel rim in the lower quarter (the hub may sit below the frame, as in ETS's cabs)
	const double Deg = 3.14159265358979323846 / 180.0;
	HTS_CHECK(DefaultPitchDeg <= -3.0 && DefaultPitchDeg >= -6.0);
	const double Horizon = ScreenYFraction(1000.0, 0.0, DefaultPitchDeg, FovDeg, 16.0 / 9.0);
	HTS_CHECK_MSG(Horizon >= 0.40 && Horizon <= 0.45, "the horizon at " + HtsTest::Show(Horizon));
	// the cab's wheel: radius 0.265 m, the column tilted 30 to 50 degrees from horizontal (forward and down; the fit of the Yak's wheel found 49)
	for (double Tilt = 30.0; Tilt <= 50.0; Tilt += 5.0)
	{
		const double T = Tilt * Deg;
		const Vec3 N{ std::cos(T), 0.0, -std::sin(T) };
		const double Rim = 0.265;
		const Vec3 Eye = EyeFromWheel(Vec3{ 0, 0, 0 }, N);                             // the wheel centre is the origin
		const Vec3 Top{ Rim * std::sin(T), 0.0, Rim * std::cos(T) };
		const double YTop = ScreenYFraction(Top.X - Eye.X, Top.Z - Eye.Z, DefaultPitchDeg, FovDeg, 16.0 / 9.0);
		HTS_CHECK_MSG(YTop >= 0.68 && YTop <= 0.85, "the rim top at " + HtsTest::Show(YTop) + " of the height, tilt " + HtsTest::Show(Tilt));      // the top of the wheel shows, below the road ahead
		HTS_CHECK(Eye.X < -0.3 && Eye.Z > 0.3 && Eye.Z < 0.6);                            // behind the wheel, a head's height above its centre
	}
	// the wheel on the other side (right-hand drive): the same, the eye on the wheel's side
	const Vec3 R = EyeFromWheel(Vec3{ 2.4, 0.55, 1.85 }, Vec3{ 0.65, 0.0, -0.76 });
	HTS_CHECK_NEAR(R.Y, 0.55, 1e-9);
	HTS_CHECK(!std::isfinite(ScreenYFraction(Nan, 0.0, DefaultPitchDeg, FovDeg, 16.0 / 9.0)));
	HTS_CHECK(!std::isfinite(ScreenYFraction(1.0, 0.0, DefaultPitchDeg, FovDeg, 0.0)));
	HTS_CHECK(!std::isfinite(ScreenYFraction(-1.0, 0.0, DefaultPitchDeg, FovDeg, 16.0 / 9.0)));      // behind the camera
}

HTS_TEST(Cockpit_The_Camera_Is_Cut_Not_Flown_Through_The_Cab)
{
	// QA: at the start of the blend into view 1 the camera was inside the roof lining (the straight path from the chase camera to the eye crosses the cab)
	HTS_CHECK(!BlendBetweenViews(2, 1));
	HTS_CHECK(!BlendBetweenViews(1, 2));
	HTS_CHECK(!BlendBetweenViews(3, 1));
	HTS_CHECK(!BlendBetweenViews(1, 4));
	HTS_CHECK(!BlendBetweenViews(4, 2));                                                // the bumper camera is at the body too
	HTS_CHECK(BlendBetweenViews(2, 3));                                                 // outside to outside keeps the 0.3 s blend
	HTS_CHECK(BlendBetweenViews(2, 6));
	HTS_CHECK(BlendBetweenViews(5, 7));
	HTS_CHECK(!BlendBetweenViews(0, 2) || BlendBetweenViews(0, 2));                     // a bad index never crashes
}

// ---- a faint light in the cab (QA: in forest shade the whole interior was near-black, the dash a silhouette) ----

HTS_TEST(Cockpit_Cab_Light_Only_In_The_Cab_View_And_Bounded)
{
	HTS_CHECK(CabLightCandela(1, 1500.0) == 1500.0);
	for (int V : { 2, 3, 4, 5, 6, 7 }) HTS_CHECK(CabLightCandela(V, 1500.0) == 0.0);       // the light inside the cab never lights the truck seen from outside
	HTS_CHECK(CabLightCandela(1, 0.0) == 0.0);
	HTS_CHECK(CabLightCandela(1, -50.0) == 0.0);
	HTS_CHECK(CabLightCandela(1, Nan) == 0.0);
	HTS_CHECK(CabLightCandela(1, 1e9) == MaxCabLightCd);                                    // a typo in the console variable cannot blind the driver
	HTS_CHECK(CabLightDefaultCd > 0.0 && CabLightDefaultCd <= MaxCabLightCd);
}

HTS_TEST(Cockpit_Cab_Light_Fades_Out_At_Dusk_Because_The_Night_Exposure_Would_Blow_It_Out)
{
	// QA (vehicles session, MonsoonDusk, cab view): with the light on the whole cab was overexposed white, off it was right: the eye adapts up in the dark, so a fixed light must go out with the daylight
	HTS_CHECK_NEAR(CabLightDayFactor(12.0), 1.0, 1e-12);
	HTS_CHECK_NEAR(CabLightDayFactor(9.0), 1.0, 1e-12);
	HTS_CHECK_NEAR(CabLightDayFactor(17.0), 1.0, 1e-12);
	HTS_CHECK(CabLightDayFactor(18.0) < 1.0 && CabLightDayFactor(18.0) > 0.5);          // the first dimming of the dusk
	HTS_CHECK(CabLightDayFactor(18.5) < 0.4);                                           // a dusk shot: nearly out
	HTS_CHECK(CabLightDayFactor(19.5) == 0.0 && CabLightDayFactor(23.0) == 0.0 && CabLightDayFactor(2.0) == 0.0);
	double Prev = 1.0;
	for (double H = 17.0; H <= 20.0; H += 0.1) { const double F = CabLightDayFactor(H); HTS_CHECK(F <= Prev + 1e-12 && F >= 0.0); Prev = F; }      // dims smoothly, never up in the evening
	HTS_CHECK(CabLightDayFactor(6.0) < 0.5 && CabLightDayFactor(7.0) == 1.0);          // and comes back in the morning
	HTS_CHECK(CabLightDayFactor(Nan) == 0.0);                                           // an hour that is not known: no light rather than a white cab
	// the intensity takes the factor
	HTS_CHECK_NEAR(CabLightCandela(1, 1500.0, 0.5), 750.0, 1e-9);
	HTS_CHECK(CabLightCandela(1, 1500.0, 0.0) == 0.0);
	HTS_CHECK(CabLightCandela(2, 1500.0, 1.0) == 0.0);
	HTS_CHECK_NEAR(CabLightCandela(1, 1500.0), 1500.0, 1e-9);                           // the factor defaults to 1
	HTS_CHECK(CabLightCandela(1, 1500.0, Nan) == 0.0);
	HTS_CHECK(CabLightCandela(1, 1500.0, 5.0) == 1500.0);                                // clamped to 1
}

// ---- the producer's hand test, night of 2026-10-27 (steer film): "I cannot see the road in a turn", "the wheel rolling is very bad", "so zoomed" ----

namespace
{
	/** The follower as it was until 2026-10-28 (exponential of 0.06 s, 300 degrees a second at most): only for the before / after table of the steer film. */
	class LegacyFollower
	{
	public:
		double Update(double TargetRad, double Dt)
		{
			S += (TargetRad - S) * (1.0 - std::exp(-Dt / 0.06));
			A += std::clamp(S - A, -5.235987755982989 * Dt, 5.235987755982989 * Dt);
			return A;
		}
	private:
		double A = 0.0, S = 0.0;
	};
}

HTS_TEST(Cockpit_Wheel_Visual_Angle_Is_Continuous_Rate_Limited_Eased_And_Never_Wrapped)
{
	const double Deg = 3.14159265358979323846 / 180.0;
	// producer 2026-10-30: "the response is very late". The picture shows the steering within a few hundredths of a second, at a hand's emergency rate at most (1200 deg/s: NHTSA DOT HS 809 875 963 sustained,
	// 1819 peak), accelerating and braking at 30000 deg/s2 (was 240 deg/s and 800 deg/s2, producer 2026-10-28: the picture then trailed the steering by 0.6-0.8 s)
	HTS_CHECK_NEAR(WheelFollower::MaxRateRadS / Deg, 1200.0, 1e-9);
	HTS_CHECK_NEAR(WheelFollower::AccelRadS2 / Deg, 30000.0, 1e-9);
	// a step to the full 450 degrees (the sim's wheel goes there in 0.6 s = 700 deg/s)
	WheelFollower F;
	double Prev = 0.0, PrevRate = 0.0, MaxRate = 0.0, MaxAcc = 0.0, MaxA = 0.0, T = 0.0, TFull = -1.0, A01 = 0.0, V01 = 0.0;
	bool bMono = true;
	for (int I = 0; I < 720; ++I)                                                       // 6 s at 120 Hz
	{
		const double A = F.Update(450.0 * Deg, 1.0 / 120.0);
		T += 1.0 / 120.0;
		const double Rate = (A - Prev) * 120.0;
		MaxRate = std::max(MaxRate, std::fabs(Rate));
		if (I > 0) MaxAcc = std::max(MaxAcc, std::fabs(Rate - PrevRate) * 120.0);
		if (A < Prev - 1e-12) bMono = false;
		MaxA = std::max(MaxA, A);
		if (TFull < 0.0 && A >= 449.0 * Deg) TFull = T;
		if (I == 11) { A01 = A; V01 = Rate; }                                           // after 0.1 s
		Prev = A; PrevRate = Rate;
	}
	HTS_CHECK(bMono);                                                                   // one way only: no wrap, no snap back
	HTS_CHECK_MSG(MaxRate <= 1200.0 * Deg * 1.001, "the fastest the wheel turned: " + HtsTest::Show(MaxRate / Deg) + " deg/s");
	HTS_CHECK_MSG(MaxAcc <= 30000.0 * Deg * 1.02, "the hardest it speeded up or slowed: " + HtsTest::Show(MaxAcc / Deg) + " deg/s2");    // the ease-in and the ease-out
	HTS_CHECK_MSG(MaxA <= 450.5 * Deg, "overshoot: " + HtsTest::Show(MaxA / Deg - 450.0) + " deg");                                          // it settles without swinging past
	HTS_CHECK_NEAR(F.Value(), 450.0 * Deg, 1e-4);                                       // and gets there, unwrapped (450, not 90)
	HTS_CHECK_MSG(TFull >= 0.35 && TFull <= 0.6, "time to 449 degrees: " + HtsTest::Show(TFull) + " s");                  // 450 degrees at 1200 deg/s: 0.375 s plus the ease
	HTS_CHECK_MSG(A01 >= 60.0 * Deg && V01 <= 1200.0 * Deg * 1.001, "after 0.1 s " + HtsTest::Show(A01 / Deg) + " deg at " + HtsTest::Show(V01 / Deg) + " deg/s");
	// the ease-out: 5 degrees from the target it slows to the gain's 40 per second (200 deg/s)
	WheelFollower E;
	double Tt = 0.0;
	while (E.Update(450.0 * Deg, 1.0 / 240.0) < 445.0 * Deg && Tt < 10.0) Tt += 1.0 / 240.0;
	const double Before = E.Value();
	E.Update(450.0 * Deg, 1.0 / 240.0);
	HTS_CHECK_MSG((E.Value() - Before) * 240.0 <= 220.0 * Deg, "rate 5 degrees before the end: " + HtsTest::Show((E.Value() - Before) * 240.0 / Deg) + " deg/s");
	// back through zero to the other lock: continuous, the same limits, signed
	WheelFollower G;
	for (int I = 0; I < 720; ++I) G.Update(450.0 * Deg, 1.0 / 120.0);
	double Last = G.Value(), Worst = 0.0;
	for (int I = 0; I < 1200; ++I) { const double A = G.Update(-450.0 * Deg, 1.0 / 120.0); Worst = std::max(Worst, std::fabs(A - Last)); Last = A; }
	HTS_CHECK(Worst <= 1200.0 * Deg / 120.0 * 1.001);
	HTS_CHECK_NEAR(Last, -450.0 * Deg, 1e-4);
	// the frame rate does not matter (30, 60, 144 Hz, a hitch of 0.2 s inside)
	WheelFollower A30, A60, A144, Hitch;
	for (int I = 0; I < 30; ++I) A30.Update(300.0 * Deg, 1.0 / 30.0);
	for (int I = 0; I < 60; ++I) A60.Update(300.0 * Deg, 1.0 / 60.0);
	for (int I = 0; I < 144; ++I) A144.Update(300.0 * Deg, 1.0 / 144.0);
	for (int I = 0; I < 200; ++I) Hitch.Update(300.0 * Deg, 1.0 / 60.0);
	Hitch.Update(300.0 * Deg, 0.2);
	for (int I = 0; I < 7; ++I) Hitch.Update(300.0 * Deg, 1.0 / 60.0);
	HTS_CHECK_NEAR(A30.Value(), A144.Value(), 1.0 * Deg);
	HTS_CHECK_NEAR(A60.Value(), A144.Value(), 1.0 * Deg);
	HTS_CHECK(std::fabs(Hitch.Value() - 300.0 * Deg) < 1.0 * Deg);                      // a hitch moves it on, never past
	// a small move is followed closely (no dead zone, no stuck wheel): 3 degrees in half a second
	WheelFollower Small;
	for (int I = 0; I < 60; ++I) Small.Update(3.0 * Deg, 1.0 / 120.0);
	HTS_CHECK(std::fabs(Small.Value() - 3.0 * Deg) < 0.2 * Deg);
	// bad numbers change nothing
	WheelFollower B;
	B.Update(100.0 * Deg, 0.1);
	const double V = B.Value();
	B.Update(Nan, 0.1); B.Update(1.0, Nan); B.Update(1.0, -1.0); B.Update(1.0, 0.0);
	HTS_CHECK_NEAR(B.Value(), V, 1e-12);
	HTS_CHECK(std::isfinite(B.Update(1e9, 0.016)) && std::fabs(B.Value()) <= 20.0 * 3.14159265358979323846);       // a runaway target is clamped to a sane number of turns
	HTS_CHECK(std::isfinite(B.Update(INFINITY, 0.016)));
}

HTS_TEST(Cockpit_Steer_Film_Table_A_1_5_s_A_Press_At_5_And_40_kmh)
{
	// the cab view's steering wheel as filmed: A held for 1.5 s, then let go; the road wheels from the keys' SteeringFeel, the picture from the follower, the first one (300 deg/s) and now (1200 deg/s,
	// 25 ms behind: producer 2026-10-30 "the response is very late"; 240 deg/s trailed by 0.6-0.8 s)
	const double Deg = 3.14159265358979323846 / 180.0;
	const double Speeds[2] = { 5.0 / 3.6, 40.0 / 3.6 };
	double MaxOldRate[2] = {}, MaxNewRate[2] = {}, Peak[2] = {}, MaxLag[2] = {};
	for (int S = 0; S < 2; ++S)
	{
		SteeringFeel Feel;
		WheelFollower New;
		LegacyFollower Old;
		const double MaxSteer = 36.0 * Deg;
		std::printf("    1.5 s A press at %.0f km/h: t [s]   road wheel [deg]   wheel asked [deg]   old visual (300 deg/s)   new visual (1200 deg/s, 25 ms)\n", Speeds[S] * 3.6);
		double PrevOld = 0.0, PrevNew = 0.0;
		for (int I = 1; I <= 240; ++I)                                                   // 4 s at 60 Hz
		{
			const double T = I / 60.0;
			const double Road = Feel.Update(1.0 / 60.0, T <= 1.5 ? -1.0 : 0.0, false, Speeds[S], 0.0, 4.5, MaxSteer) * MaxSteer;       // A = left = a negative axis
			const double Asked = SteeringWheelAngle(Road);
			const double O = Old.Update(Asked, 1.0 / 60.0), N = New.Update(Asked, 1.0 / 60.0);
			MaxOldRate[S] = std::max(MaxOldRate[S], std::fabs(O - PrevOld) * 60.0);
			MaxNewRate[S] = std::max(MaxNewRate[S], std::fabs(N - PrevNew) * 60.0);
			Peak[S] = std::max(Peak[S], std::fabs(N));
			MaxLag[S] = std::max(MaxLag[S], std::fabs(N - Asked));
			PrevOld = O; PrevNew = N;
			if (I % 15 == 0) std::printf("    %27.2f   %16.1f   %17.1f   %22.1f   %29.1f\n", T, Road / Deg, Asked / Deg, O / Deg, N / Deg);
		}
		HTS_CHECK_MSG(MaxNewRate[S] <= 1200.0 * Deg * 1.001, "new visual rate at " + HtsTest::Show(Speeds[S] * 3.6) + " km/h: " + HtsTest::Show(MaxNewRate[S] / Deg) + " deg/s");
		HTS_CHECK_MSG(MaxLag[S] <= 75.0 * Deg, "the picture behind the steering it shows (at most 0.06 s at the 1200 deg/s cap: the key ramp starts faster) at " + HtsTest::Show(Speeds[S] * 3.6) + " km/h: " + HtsTest::Show(MaxLag[S] / Deg) + " deg");
	}
	HTS_CHECK_MSG(MaxOldRate[0] > 200.0 * Deg, "the old picture turned " + HtsTest::Show(MaxOldRate[0] / Deg) + " deg/s at 5 km/h: that is what the producer saw");
	HTS_CHECK_MSG(Peak[0] > 150.0 * Deg, "at 5 km/h the wheel does turn visibly: " + HtsTest::Show(Peak[0] / Deg) + " deg");
	HTS_CHECK(Peak[1] < Peak[0]);                                                        // the speed limits the lock: at 40 km/h the wheel turns less
}

HTS_TEST(Cockpit_Look_Ahead_Into_Turns_Yaws_Toward_The_Curve_Smoothly_And_Looks_Down_Descents)
{
	// D-COCK1: the head turns toward the TANGENT POINT of the bend (Land & Lee 1994: drivers look at the inside edge where the road turns away); the point lies acos(1 - d k) off the heading for a path
	// curvature k (from the steering: tan(road wheel) / wheelbase) and the eye d metres from the inner edge; the head takes HeadShareOfGaze of it, at most MaxLookYawDeg; right = positive yaw
	const double Deg = kPi / 180.0;
	auto Expect = [](double RoadWheelDeg, double Wb)
	{
		const double K = std::tan(std::fabs(RoadWheelDeg) * 3.14159265358979323846 / 180.0) / Wb;
		const double C = 1.0 - TangentEdgeM * K;
		const double Th = C <= 0.0 ? 90.0 : std::acos(C) * 180.0 / 3.14159265358979323846;
		return std::min(HeadShareOfGaze * Th, MaxLookYawDeg) * (RoadWheelDeg < 0.0 ? -1.0 : 1.0);
	};
	for (double A : { 0.5, 2.0, 5.0, 10.0, 20.0, 30.0, 36.0 }) { HTS_CHECK_NEAR(LookAheadTargetYawDeg(A), Expect(A, LookWheelbaseM), 1e-9); HTS_CHECK_NEAR(LookAheadTargetYawDeg(-A), -LookAheadTargetYawDeg(A), 1e-12); }
	HTS_CHECK_NEAR(LookAheadTargetYawDeg(0.0), 0.0, 1e-12);
	HTS_CHECK_NEAR(LookAheadTargetYawDeg(Nan), 0.0, 1e-12);
	HTS_CHECK_NEAR(LookAheadTargetYawDeg(20.0, Nan), 0.0, 1e-12);
	HTS_CHECK_NEAR(LookAheadTargetYawDeg(20.0, 0.0), 0.0, 1e-12);                     // no wheelbase: no curvature, no look
	HTS_CHECK_NEAR(LookAheadTargetYawDeg(20.0, -5.0), 0.0, 1e-12);
	HTS_CHECK(std::fabs(LookAheadTargetYawDeg(1e9)) <= MaxLookYawDeg + 1e-12);          // a wild angle: the cap, no NaN
	HTS_CHECK(std::fabs(LookAheadTargetYawDeg(90.0)) <= MaxLookYawDeg + 1e-12);         // tan(90) is huge
	// the cases of the corridor (the Tahr, wheelbase 5.6 m): the hairpin above Kosi (R 10.6 m) and a fast NH 109 bend (R 200 m)
	const double HairpinWheel = std::atan(LookWheelbaseM / 10.6) / Deg, FastWheel = std::atan(LookWheelbaseM / 200.0) / Deg;
	HTS_CHECK_MSG(LookAheadTargetYawDeg(-HairpinWheel) <= -18.0 && LookAheadTargetYawDeg(-HairpinWheel) >= -30.0, "hairpin head yaw " + HtsTest::Show(LookAheadTargetYawDeg(-HairpinWheel)));      // a left hairpin: the head well round to the left (the old rule: 6.9)
	HTS_CHECK_MSG(LookAheadTargetYawDeg(FastWheel) >= 3.0 && LookAheadTargetYawDeg(FastWheel) <= 7.0, "fast bend head yaw " + HtsTest::Show(LookAheadTargetYawDeg(FastWheel)));                      // a fast bend: a few degrees
	// more steering never looks less (monotonic), and the step between neighbouring angles is small (no jump at the cap)
	double Prev = 0.0;
	for (double A = 0.0; A <= 45.0; A += 0.25) { const double Y = LookAheadTargetYawDeg(A); HTS_CHECK(Y >= Prev - 1e-12 && Y - Prev < 2.5); Prev = Y; }
	// descents: look a little down, never up on a climb, at most 4 degrees
	HTS_CHECK_NEAR(LookAheadTargetPitchDeg(0.0), 0.0, 1e-12);
	HTS_CHECK_NEAR(LookAheadTargetPitchDeg(+10.0), 0.0, 1e-12);                        // a climb: nothing
	HTS_CHECK(LookAheadTargetPitchDeg(-10.0) < 0.0 && LookAheadTargetPitchDeg(-10.0) >= -4.0);
	HTS_CHECK_NEAR(LookAheadTargetPitchDeg(-50.0), -4.0, 1e-12);
	HTS_CHECK_NEAR(LookAheadTargetPitchDeg(Nan), 0.0, 1e-12);
	// smoothing: an exact exponential of 0.4 s, no overshoot, the same at any frame rate
	const double T48 = LookAheadTargetYawDeg(48.0);
	LookAhead L;
	double Last = 0.0;
	for (int I = 0; I < 120; ++I) { const LookOffset O = L.Update(48.0, -10.0, 1.0 / 60.0); HTS_CHECK(O.YawDeg >= Last - 1e-12 && O.YawDeg <= T48 + 1e-12); Last = O.YawDeg; }
	HTS_CHECK(Last > 0.95 * T48);
	LookAhead A, B;
	for (int I = 0; I < 30; ++I) A.Update(48.0, 0.0, 1.0 / 60.0);
	for (int I = 0; I < 72; ++I) B.Update(48.0, 0.0, 1.0 / 144.0);
	HTS_CHECK_NEAR(A.Update(48.0, 0.0, 1e-6).YawDeg, B.Update(48.0, 0.0, 1e-6).YawDeg, 1e-6);
	// after 0.4 s about 63 % of the way
	LookAhead C;
	double Y = 0.0;
	for (int I = 0; I < 24; ++I) Y = C.Update(48.0, 0.0, 1.0 / 60.0).YawDeg;
	HTS_CHECK(Y > T48 * 0.6 && Y < T48 * 0.66);
	// straight again: it comes back; bad numbers change nothing; switched off it is zero
	for (int I = 0; I < 240; ++I) Y = C.Update(0.0, 0.0, 1.0 / 60.0).YawDeg;
	HTS_CHECK(std::fabs(Y) < 0.05);
	const LookOffset Bad = C.Update(Nan, Nan, Nan);
	HTS_CHECK(std::isfinite(Bad.YawDeg) && std::isfinite(Bad.PitchDeg));
	LookAhead Off;
	for (int I = 0; I < 60; ++I) HTS_CHECK(Off.Update(48.0, -20.0, 1.0 / 60.0, false).YawDeg == 0.0);
}

HTS_TEST(Cockpit_Field_Of_View_Default_And_Setting_Range)
{
	HTS_CHECK(FovDeg >= 88.0 && FovDeg <= 90.0);                                        // the head: 88-90 (70 looked zoomed)
	HTS_CHECK_NEAR(ClampFovDeg(89.0), 89.0, 1e-12);
	HTS_CHECK_NEAR(ClampFovDeg(30.0), 60.0, 1e-12);                                     // the slider 60-110
	HTS_CHECK_NEAR(ClampFovDeg(150.0), 110.0, 1e-12);
	HTS_CHECK_NEAR(ClampFovDeg(Nan), FovDeg, 1e-12);
	HTS_CHECK(!LookSwingsBack(1));                                                      // the cab look stays (producer 1 Nov 18:0x; was: back after 1.5 s)
}

// ---- producer order 2026-10-28 14:45: India is right-hand drive (driver on the RIGHT of the cab, traffic keeps LEFT): the cab view puts the eye on the right seat ----

namespace
{
	/** The cab seen in a mirror across the centre line (Y -> -Y): a left-hand-drive cab becomes a right-hand-drive one. */
	Vec3 Flip(const Vec3& P) { return Vec3{ P.X, -P.Y, P.Z }; }
}

HTS_TEST(Cockpit_Driver_Side_Names_And_Eye_On_Side)
{
	HTS_CHECK(DriverSideFromName("right", DriverSide::Left) == DriverSide::Right);
	HTS_CHECK(DriverSideFromName("RHD", DriverSide::Left) == DriverSide::Right);
	HTS_CHECK(DriverSideFromName("left", DriverSide::Right) == DriverSide::Left);
	HTS_CHECK(DriverSideFromName("lhd", DriverSide::Right) == DriverSide::Left);
	HTS_CHECK(DriverSideFromName("", DriverSide::Right) == DriverSide::Right);                   // not a name: the fallback
	HTS_CHECK(DriverSideFromName("centre", DriverSide::Left) == DriverSide::Left);
	// the eye of a left-hand cab (Y -0.55) put on the right seat and back, the rest of the eye untouched
	const Vec3 L{ 2.05, -0.549, 2.45 };
	const Vec3 R = EyeOnSide(L, DriverSide::Right);
	HTS_CHECK_NEAR(R.X, 2.05, 1e-12); HTS_CHECK_NEAR(R.Y, 0.549, 1e-12); HTS_CHECK_NEAR(R.Z, 2.45, 1e-12);
	const Vec3 Back = EyeOnSide(R, DriverSide::Left);
	HTS_CHECK_NEAR(Back.Y, -0.549, 1e-12);
	HTS_CHECK_NEAR(EyeOnSide(L, DriverSide::Left).Y, -0.549, 1e-12);                           // already there: unchanged (a rebuilt right-hand cab with side "right" keeps its own eye)
	HTS_CHECK_NEAR(EyeOnSide(R, DriverSide::Right).Y, 0.549, 1e-12);
	// an eye on the centre line (a bus, a cab with a centre seat) stays there; a bad number stays as it is
	HTS_CHECK_NEAR(EyeOnSide(Vec3{ 2.0, 0.0, 2.4 }, DriverSide::Right).Y, 0.0, 1e-12);
	HTS_CHECK_NEAR(EyeOnSide(Vec3{ 2.0, 0.03, 2.4 }, DriverSide::Left).Y, 0.03, 1e-12);
	HTS_CHECK(std::isnan(EyeOnSide(Vec3{ 2.0, Nan, 2.4 }, DriverSide::Right).Y));
}

HTS_TEST(Cockpit_Eye_From_The_Wheel_Is_The_Mirror_Image_For_A_Right_Hand_Cab)
{
	// the eye follows the wheel's side with no setting: a cab and its mirror image give mirrored eyes, for every column tilt and wheel height
	for (double Wy : { -0.55, -0.4, 0.4, 0.55 })
		for (double Tilt : { 0.0, 10.0, 25.0, 40.0 })
			for (double Yaw : { -6.0, 0.0, 6.0 })
			{
				const double Rad = 3.14159265358979323846 / 180.0;
				const Vec3 Wheel{ 2.35, Wy, 1.95 };
				const Vec3 Axis{ std::cos(Tilt * Rad) * std::cos(Yaw * Rad), std::cos(Tilt * Rad) * std::sin(Yaw * Rad), -std::sin(Tilt * Rad) };
				const Vec3 A = EyeFromWheel(Wheel, Axis), B = EyeFromWheel(Flip(Wheel), Flip(Axis));
				HTS_CHECK_NEAR(A.X, B.X, 1e-9); HTS_CHECK_NEAR(A.Y, -B.Y, 1e-9); HTS_CHECK_NEAR(A.Z, B.Z, 1e-9);
				// the eye stays on the wheel's side of the centre line (the column does not tilt it across)
				if (std::fabs(Yaw) <= 6.0) HTS_CHECK(A.Y * Wy > 0.0);
				// the data eye of the left cab and the derived eye of the right cab are not far apart after the side is applied: still plausible
				const Vec3 Authored{ 2.05, -0.549, 2.45 };
				HTS_CHECK(EyeIsPlausible(EyeOnSide(A, DriverSide::Right), EyeOnSide(Authored, DriverSide::Right)) == EyeIsPlausible(EyeOnSide(Flip(A), DriverSide::Left), EyeOnSide(Flip(Authored), DriverSide::Left)));
			}
}

HTS_TEST(Cockpit_Wheel_Fit_Mirror_Image_Gives_A_Mirrored_Hub_And_Axis)
{
	// the steering wheel fit of a right-hand cab: the hub and the column axis are the mirror image of the left-hand cab's (the axis up to its sign), so the picture's wheel turns about the right column
	const double Rad = 3.14159265358979323846 / 180.0;
	std::vector<Vec3> Pts, Mir;
	const double Tilt = 28.0 * Rad;
	for (int I = 0; I < 120; ++I)
	{
		const double A = I * 2.0 * 3.14159265358979323846 / 120.0, R = 0.22 + 0.01 * (I % 2);
		// a rim in the plane whose normal tilts down by Tilt from forward; the wheel hub at (2.3, -0.5, 1.9)
		const Vec3 P{ 2.3 + R * std::sin(A) * std::sin(Tilt), -0.5 + R * std::cos(A), 1.9 + R * std::sin(A) * std::cos(Tilt) };
		Pts.push_back(P); Mir.push_back(Flip(P));
	}
	const DiscFit L = FitDisc(Pts), M = FitDisc(Mir);
	HTS_REQUIRE(L.bOk && M.bOk);
	HTS_CHECK_NEAR(M.Centre.X, L.Centre.X, 1e-6); HTS_CHECK_NEAR(M.Centre.Y, -L.Centre.Y, 1e-6); HTS_CHECK_NEAR(M.Centre.Z, L.Centre.Z, 1e-6);
	const double Dot = M.Normal.X * L.Normal.X - M.Normal.Y * L.Normal.Y + M.Normal.Z * L.Normal.Z;       // the mirrored normal (or its negative) is the right cab's
	HTS_CHECK_NEAR(std::fabs(Dot), 1.0, 1e-6);
	HTS_CHECK(M.Centre.Y > 0.0 && L.Centre.Y < 0.0);
}

HTS_TEST(Cockpit_Look_Smoother_Follows_The_Raw_Look_At_Six_Per_Second_Exactly)
{
	// physics session's Unity-vs-UE comparison: in Unity the eye's rotation moved to its target at k = 1 - exp(-6 dt), a time constant of 0.17 s; ours put the raw mouse delta straight on the camera
	HTS_CHECK_NEAR(LookSmoother::RatePerS, 6.0, 1e-12);
	LookSmoother S;
	HTS_CHECK_NEAR(S.Value(), 0.0, 1e-12);
	S.Update(30.0, 1.0 / 6.0);                                                           // one time constant: 63.2 % of the way
	HTS_CHECK_NEAR(S.Value(), 30.0 * (1.0 - std::exp(-1.0)), 1e-9);
	// exact for any frame time: one second of a held target at 20, 60 and 144 Hz and as one 0.9 s + 0.1 s step all land on the same angle
	LookSmoother A20, A60, A144, A2;
	for (int I = 0; I < 20; ++I) A20.Update(-40.0, 1.0 / 20.0);
	for (int I = 0; I < 60; ++I) A60.Update(-40.0, 1.0 / 60.0);
	for (int I = 0; I < 144; ++I) A144.Update(-40.0, 1.0 / 144.0);
	A2.Update(-40.0, 0.9); A2.Update(-40.0, 0.1);
	HTS_CHECK_NEAR(A20.Value(), A144.Value(), 1e-9); HTS_CHECK_NEAR(A60.Value(), A144.Value(), 1e-9); HTS_CHECK_NEAR(A2.Value(), A144.Value(), 1e-9);
	HTS_CHECK_NEAR(A60.Value(), -40.0 * (1.0 - std::exp(-6.0)), 1e-9);
	// a step never overshoots and never reverses; a reversal of the target comes back without a jump
	LookSmoother M;
	double Prev = 0.0;
	bool bOk = true;
	for (int I = 0; I < 240; ++I) { const double V = M.Update(110.0, 1.0 / 60.0); if (V < Prev - 1e-12 || V > 110.0 + 1e-12) bOk = false; Prev = V; }
	HTS_CHECK(bOk);
	double Worst = 0.0, Last = M.Value();
	for (int I = 0; I < 240; ++I) { const double V = M.Update(-110.0, 1.0 / 60.0); Worst = std::max(Worst, std::fabs(V - Last)); Last = V; }
	HTS_CHECK(Worst < 110.0 * 6.0 / 60.0 * 2.0 + 1e-9);                                  // the biggest step in a frame is bounded by the rate: no jump
	HTS_CHECK_NEAR(Last, -110.0, 0.05);
	// a still target stays still, a snap (the test hook, a view change) sets it at once, bad numbers change nothing
	LookSmoother N;
	N.Snap(12.0);
	HTS_CHECK_NEAR(N.Update(12.0, 0.016), 12.0, 1e-12);
	N.Update(Nan, 0.016); N.Update(5.0, Nan); N.Update(5.0, -1.0); N.Update(5.0, 0.0);
	HTS_CHECK_NEAR(N.Value(), 12.0, 1e-12);
	N.Snap(Nan);
	HTS_CHECK_NEAR(N.Value(), 12.0, 1e-12);
	HTS_CHECK(std::isfinite(N.Update(1e9, 1e9)));                                        // a huge frame: it arrives, finite
	// half a second after a quick mouse flick of 60 degrees the picture has 95 % of it (not yet all of it): smooth, not sluggish
	LookSmoother Flick;
	for (int I = 0; I < 30; ++I) Flick.Update(60.0, 1.0 / 60.0);
	HTS_CHECK(Flick.Value() > 56.0 && Flick.Value() < 60.0);
}

// ---- D-COCK1 (producer 1 Nov, play test of the corridor in the cab: "the cockpit view of ETS or SnowRunner is better ... here I don't get much idea of the road") ----

HTS_TEST(Cockpit_Look_Into_Turns_Uses_The_Truck_Wheelbase_And_The_Setting)
{
	// a longer wheelbase needs more steering for the same bend: the same road wheel angle means a gentler bend and a smaller look
	HTS_CHECK(LookAheadTargetYawDeg(20.0, 7.0) < LookAheadTargetYawDeg(20.0, 4.0));
	LookAhead A, B;
	LookOffset O1, O2;
	for (int I = 0; I < 180; ++I) { O1 = A.Update(20.0, 0.0, 1.0 / 60.0, true, 4.0); O2 = B.Update(20.0, 0.0, 1.0 / 60.0, true, 7.0); }       // 3 s = 7.5 time constants
	HTS_CHECK_NEAR(O1.YawDeg, LookAheadTargetYawDeg(20.0, 4.0), 0.02);
	HTS_CHECK_NEAR(O2.YawDeg, LookAheadTargetYawDeg(20.0, 7.0), 0.02);
	// switched off mid-turn (the setting, or reversing): straight ahead at once, and it starts again from straight ahead
	const LookOffset Off = A.Update(20.0, -10.0, 1.0 / 60.0, false, 4.0);
	HTS_CHECK(Off.YawDeg == 0.0 && Off.PitchDeg == 0.0);
	HTS_CHECK(A.Update(20.0, 0.0, 1.0 / 60.0, true, 4.0).YawDeg < 0.1 * LookAheadTargetYawDeg(20.0, 4.0));
	// the steering flicked left-right at 2 Hz (keyboard taps): the head never swings past what the steering asks
	LookAhead F;
	double Max = 0.0;
	for (int I = 0; I < 240; ++I) { const double S = ((I / 15) % 2 == 0) ? 15.0 : -15.0; Max = std::fmax(Max, std::fabs(F.Update(S, 0.0, 1.0 / 60.0).YawDeg)); }
	HTS_CHECK(Max < LookAheadTargetYawDeg(15.0));
	// a frame that lasts a second (a hitch): no overshoot, no NaN
	LookAhead H;
	const LookOffset Big = H.Update(36.0, 0.0, 1.0);
	HTS_CHECK(std::isfinite(Big.YawDeg) && Big.YawDeg <= LookAheadTargetYawDeg(36.0) + 1e-9 && Big.YawDeg > 0.0);
}

HTS_TEST(Cockpit_Head_Tilts_Into_The_Bend_A_Little_And_Is_Bounded)
{
	// Zikovitz & Harris 1999 (Ergonomics 42): drivers tilt the head INTO the bend (towards its centre), passengers sway out; the size is a design value (LeanDegPerMs2, at most MaxLeanDeg)
	HTS_CHECK(LeanDegPerMs2 > 0.0 && LeanDegPerMs2 <= 1.0);
	HTS_CHECK(MaxLeanDeg >= 1.0 && MaxLeanDeg <= 5.0);
	HeadBob Calm;
	for (int I = 0; I < 300; ++I) Calm.Update(0.0, 0.0, 1.0 / 60.0);
	HTS_CHECK(Calm.LeanDeg() == 0.0);
	HeadBob R;
	for (int I = 0; I < 300; ++I) R.Update(0.0, 3.0, 1.0 / 60.0);                     // a right bend at 0.3 g: the acceleration points right, the head tilts right (into the bend)
	HTS_CHECK_NEAR(R.LeanDeg(), LeanDegPerMs2 * 3.0, 0.02);
	HeadBob L;
	for (int I = 0; I < 300; ++I) L.Update(0.0, -3.0, 1.0 / 60.0);
	HTS_CHECK_NEAR(L.LeanDeg(), -R.LeanDeg(), 1e-9);                                     // a mirror image
	// the opposite sense to the cab's own roll (the body rolls out of the bend: HtsVehFeel SwayTargetFor), so the head keeps nearer the horizon
	const SwayTarget Body = SwayTargetFor(0.0, 3.0, 0.5, 0.4, 3.0);
	HTS_CHECK(Body.RollDeg * R.LeanDeg() < 0.0);
	// a crash (30 g sideways): bounded; a bad number: no NaN
	HeadBob Hit;
	for (int I = 0; I < 120; ++I) { Hit.Update(0.0, 300.0, 1.0 / 60.0); HTS_CHECK(std::fabs(Hit.LeanDeg()) <= MaxLeanDeg + 1e-12); }
	Hit.Update(Nan, Nan, Nan);
	HTS_CHECK(std::isfinite(Hit.LeanDeg()));
	// smooth: the tilt builds over a few frames (the 2.5 Hz spring), it does not jump in one frame
	HeadBob S;
	S.Update(0.0, 3.0, 1.0 / 60.0);
	HTS_CHECK(S.LeanDeg() < 0.25 * LeanDegPerMs2 * 3.0);
}

namespace
{
	/** A flat rectangle (two triangles) between X0..X1 and Y0..Y1 at height Z: a bonnet top, a dashboard shelf. */
	void AddFlat(std::vector<CabTri>& T, double X0, double X1, double Y0, double Y1, double Z)
	{
		T.push_back(CabTri{ Vec3{ X0, Y0, Z }, Vec3{ X1, Y0, Z }, Vec3{ X1, Y1, Z } });
		T.push_back(CabTri{ Vec3{ X0, Y0, Z }, Vec3{ X1, Y1, Z }, Vec3{ X0, Y1, Z } });
	}
	/** A vertical post (a thin wall) from Z0 to Z1 standing at X across Y +- W: an A-pillar. */
	void AddPost(std::vector<CabTri>& T, double X, double Y, double W, double Z0, double Z1)
	{
		T.push_back(CabTri{ Vec3{ X, Y - W, Z0 }, Vec3{ X, Y + W, Z0 }, Vec3{ X, Y + W, Z1 } });
		T.push_back(CabTri{ Vec3{ X, Y - W, Z0 }, Vec3{ X, Y + W, Z1 }, Vec3{ X, Y - W, Z1 } });
	}
}

HTS_TEST(Cockpit_Sight_Line_Over_The_Bonnet_Finds_The_Near_Road)
{
	// the eye 2.4 m over the ground, a bonnet top 0.4 m below it reaching 3.5 m ahead: the road shows from atan(0.4 / 3.5) = 6.52 degrees down, on flat ground 2.4 / tan(6.52) = 21 m ahead
	std::vector<CabTri> T;
	AddFlat(T, 1.0, 3.5, -1.0, 1.0, -0.4);
	const Vec3 Eye{ 0, 0, 0 };
	const double D = ClearDepressionDeg(T, Eye, 0.0);
	HTS_CHECK_NEAR(D, std::atan(0.4 / 3.5) * 180.0 / kPi, 1e-6);
	HTS_CHECK_NEAR(NearRoadM(2.4, D), 2.4 * 3.5 / 0.4, 1e-6);
	// the same seen 10 cm higher: the road comes nearer; 20 cm further forward: nearer again
	HTS_CHECK(NearRoadM(2.5, ClearDepressionDeg(T, Vec3{ 0, 0, 0.1 }, 0.0)) < NearRoadM(2.4, D));
	HTS_CHECK(NearRoadM(2.4, ClearDepressionDeg(T, Vec3{ 0.2, 0, 0 }, 0.0)) < NearRoadM(2.4, D));
	// a dash shelf nearer and higher (its edge above the bonnet's line) hides more; one below the bonnet's line changes nothing; the order of the list does not matter
	std::vector<CabTri> Low = T;
	AddFlat(Low, 0.5, 0.9, -1.0, 1.0, -0.15);                                            // 9.5 degrees down: under the bonnet's 6.5
	HTS_CHECK_NEAR(ClearDepressionDeg(Low, Eye, 0.0), D, 1e-12);
	std::vector<CabTri> T2 = T;
	AddFlat(T2, 0.5, 0.9, -1.0, 1.0, -0.05);
	HTS_CHECK_NEAR(ClearDepressionDeg(T2, Eye, 0.0), std::atan(0.05 / 0.9) * 180.0 / kPi, 1e-6);
	std::vector<CabTri> T3(T2.rbegin(), T2.rend());
	HTS_CHECK_NEAR(ClearDepressionDeg(T3, Eye, 0.0), ClearDepressionDeg(T2, Eye, 0.0), 1e-12);
	// looking 30 degrees to the left: the bonnet (2 m wide) ends sooner: the road shows nearer
	HTS_CHECK(ClearDepressionDeg(T, Eye, -30.0) > D);
	// nothing in the way at all: the whole lower half is clear (90)
	HTS_CHECK_NEAR(ClearDepressionDeg(std::vector<CabTri>{}, Eye, 0.0), 90.0, 1e-12);
	// what is behind the eye never blocks (the seat, the back wall)
	std::vector<CabTri> Back;
	AddFlat(Back, -2.0, -0.2, -1.0, 1.0, -0.1);
	HTS_CHECK_NEAR(ClearDepressionDeg(Back, Eye, 0.0), 90.0, 1e-12);
}

HTS_TEST(Cockpit_Sight_Line_A_Pillar_Blocks_The_Horizontal_And_Bad_Input_Is_Refused)
{
	// an A-pillar 1 m ahead and 0.6 m to the left (yaw -31 degrees), 10 cm wide: straight ahead is clear, through the pillar the road is not visible at all (NaN)
	std::vector<CabTri> T;
	AddPost(T, 1.0, -0.6, 0.05, -1.0, 1.0);
	HTS_CHECK_NEAR(ClearDepressionDeg(T, Vec3{ 0, 0, 0 }, 0.0), 90.0, 1e-12);
	const double Yaw = std::atan2(-0.6, 1.0) * 180.0 / kPi;
	HTS_CHECK(std::isnan(ClearDepressionDeg(T, Vec3{ 0, 0, 0 }, Yaw)));
	// a triangle crossing the eye's own vertical (from behind to ahead): only the part ahead counts
	std::vector<CabTri> Cross{ CabTri{ Vec3{ -1.0, -1.0, -0.5 }, Vec3{ 2.0, 0.0, -0.5 }, Vec3{ -1.0, 1.0, -0.5 } } };
	HTS_CHECK_NEAR(ClearDepressionDeg(Cross, Vec3{ 0, 0, 0 }, 0.0), std::atan(0.5 / 2.0) * 180.0 / kPi, 1e-6);
	// bad input: no answer instead of a wrong one
	HTS_CHECK(std::isnan(ClearDepressionDeg(T, Vec3{ Nan, 0, 0 }, 0.0)));
	HTS_CHECK(std::isnan(ClearDepressionDeg(T, Vec3{ 0, 0, 0 }, Nan)));
	std::vector<CabTri> Bad{ CabTri{ Vec3{ 1, Nan, 0 }, Vec3{ 2, 0, 0 }, Vec3{ 2, 1, 0 } } };
	HTS_CHECK(std::isnan(ClearDepressionDeg(Bad, Vec3{ 0, 0, 0 }, 0.0)));
	std::vector<CabTri> Point{ CabTri{ Vec3{ 1, 0, -0.3 }, Vec3{ 1, 0, -0.3 }, Vec3{ 1, 0, -0.3 } } };         // a degenerate triangle (a point): no crash, a finite answer
	HTS_CHECK(std::isfinite(ClearDepressionDeg(Point, Vec3{ 0, 0, 0 }, 0.0)));
	HTS_CHECK(std::isnan(NearRoadM(2.4, 0.0)));                                           // the ray never meets flat ground
	HTS_CHECK(std::isnan(NearRoadM(2.4, Nan)));
	HTS_CHECK(std::isnan(NearRoadM(-1.0, 10.0)));
	HTS_CHECK_NEAR(NearRoadM(2.4, 90.0), 0.0, 1e-9);
	// a cab of 60,000 triangles (the Yak's body) at 25 yaws: cheap enough for a log line at spawn
	std::vector<CabTri> Many;
	for (int I = 0; I < 30000; ++I) AddFlat(Many, 1.0 + 0.0001 * I, 3.5, -1.0, 1.0, -0.4 - 0.00001 * I);
	for (double Y = -60.0; Y <= 60.0; Y += 5.0) HTS_CHECK(std::isfinite(ClearDepressionDeg(Many, Vec3{ 0, 0, 0 }, Y)));
}

HTS_TEST(Cockpit_Road_Share_Of_The_Picture)
{
	// the road on flat ground fills the picture between the horizon and the near-road line: a wider look-down band means more road; the pitch only moves the band
	const double A = RoadShareOfHeight(10.0, -5.0, 89.0, 16.0 / 9.0), B = RoadShareOfHeight(14.0, -5.0, 89.0, 16.0 / 9.0);
	HTS_CHECK(A > 0.1 && B > A);
	HTS_CHECK_NEAR(A, ScreenYFraction(1.0, -std::tan(10.0 * kPi / 180.0), -5.0, 89.0, 16.0 / 9.0) - ScreenYFraction(1.0, 0.0, -5.0, 89.0, 16.0 / 9.0), 1e-12);
	HTS_CHECK(RoadShareOfHeight(80.0, -5.0, 89.0, 16.0 / 9.0) <= 1.0 - ScreenYFraction(1.0, 0.0, -5.0, 89.0, 16.0 / 9.0) + 1e-12);    // never past the bottom of the picture
	HTS_CHECK(RoadShareOfHeight(10.0, 40.0, 89.0, 16.0 / 9.0) == 0.0);                       // looking up into the sky: no road in the picture
	HTS_CHECK(std::isnan(RoadShareOfHeight(Nan, -5.0, 89.0, 16.0 / 9.0)));
	HTS_CHECK(std::isnan(RoadShareOfHeight(10.0, -5.0, 89.0, 0.0)));
}

// ---- producer 1 Nov 18:0x on D-COCK1: "ok but not good"; the look must STAY where the player put it (ETS2), and a developer key cycles the trucks to compare cabs ----

HTS_TEST(Cockpit_Free_Look_Stays_In_The_Cab_And_Swings_Back_Outside)
{
	HTS_CHECK(!LookSwingsBack(1));                                                       // the cab: the head stays looking down at the wheel until the player looks elsewhere or presses 1 again
	for (int V : { 2, 3, 4, 5, 6, 7 }) HTS_CHECK(!LookSwingsBack(V));                   // producer 6 Dec: no view swings back by itself any more (the mouse look stays)
	HTS_CHECK(LookSwingsBack(0) && LookSwingsBack(99) && LookSwingsBack(-1));           // a bad view index: the old behaviour, never stuck
	HTS_CHECK(ChaseLookReturnDelayS >= 2.0 && ChaseLookReturnDelayS <= 4.0);
}

HTS_TEST(Cockpit_Dev_Truck_Switch_Cycles_The_Drivable_Trucks)
{
	const std::vector<std::string> Ids{ "heavy_tahr", "heavy_yak", "heavy_markhor", "artic_monal" };
	HTS_CHECK(NextTruckId(Ids, "heavy_tahr") == "heavy_yak");
	HTS_CHECK(NextTruckId(Ids, "heavy_markhor") == "artic_monal");
	HTS_CHECK(NextTruckId(Ids, "artic_monal") == "heavy_tahr");                         // wraps round
	HTS_CHECK(NextTruckId(Ids, "traffic_car_hatch_a") == "heavy_tahr");                 // not in the list (a traffic car, a renamed id): the first
	HTS_CHECK(NextTruckId(Ids, "") == "heavy_tahr");
	HTS_CHECK(NextTruckId(std::vector<std::string>{}, "heavy_tahr").empty());          // nothing to switch to: no id (the caller keeps the truck)
	HTS_CHECK(NextTruckId(std::vector<std::string>{ "heavy_tahr" }, "heavy_tahr") == "heavy_tahr");
	// every truck once in a full round, back at the start
	std::string Id = "heavy_tahr";
	std::vector<std::string> Seen;
	for (size_t I = 0; I < Ids.size(); ++I) { Id = NextTruckId(Ids, Id); Seen.push_back(Id); }
	HTS_CHECK(Id == "heavy_tahr");
	std::sort(Seen.begin(), Seen.end());
	HTS_CHECK(std::adjacent_find(Seen.begin(), Seen.end()) == Seen.end());
}
