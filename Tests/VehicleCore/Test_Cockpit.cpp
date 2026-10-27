// The cockpit view (Vehicle/Core/HtsVehCockpit.h). Producer hand test 2026-10-27: the cab view (key 1) is "very bad, it should be like ETS": the eye sits where a driver's head is (behind the steering wheel, on the
// wheel's side: right-hand drive follows the wheel), a real field of view, a gentle head bob from the body motion, and when the driver looks DOWN the head lifts and leans forward (8-12 cm up, 5-8 cm forward)
// so the instruments and the hand controls come into view. Pure logic, no Unreal.
#include "HtsTest.h"
#include "Vehicle/Core/HtsVehCockpit.h"

#include <cmath>

using namespace HtsVeh;
using namespace HtsVeh::Cockpit;

namespace
{
	const double Nan = std::nan("");
	const double kPi = 3.14159265358979323846;
}

HTS_TEST(Cockpit_Eye_Sits_Behind_The_Wheel_On_The_Wheels_Side)
{
	const Vec3 Left = EyeFromWheel(Vec3{ 2.4, -0.55, 1.9 }, Vec3{ 1, 0, 0 });
	HTS_CHECK_NEAR(Left.X, 2.4 - BackFromWheelM, 1e-12);
	HTS_CHECK_NEAR(Left.Y, -0.55, 1e-12);                                // left-hand drive: the eye is on the left
	HTS_CHECK_NEAR(Left.Z, 1.9 + UpFromWheelM, 1e-12);
	const Vec3 Right = EyeFromWheel(Vec3{ 2.4, 0.55, 1.9 }, Vec3{ 1, 0, 0 });
	HTS_CHECK_NEAR(Right.Y, 0.55, 1e-12);                                // right-hand drive (an Indian truck): the eye is on the right, nothing else to set
	// a tilted column (the wheel faces up toward the driver): the eye is back along the column, so higher; still well behind the wheel
	const double T = 30.0 * kPi / 180.0;
	const Vec3 Tilt = EyeFromWheel(Vec3{ 2.4, 0.55, 1.9 }, Vec3{ std::cos(T), 0, -std::sin(T) });
	HTS_CHECK(Tilt.X < 2.4 - 0.35 && Tilt.Z > 1.9 + UpFromWheelM);
	// an axis that is not usable (zero, NaN, pointing up or down) falls back to straight ahead
	for (const Vec3& A : { Vec3{ 0, 0, 0 }, Vec3{ Nan, 0, 0 }, Vec3{ 0, 0, 1 }, Vec3{ 0, 0, -1 } })
	{
		const Vec3 E = EyeFromWheel(Vec3{ 2.4, 0.55, 1.9 }, A);
		HTS_CHECK_NEAR(E.X, 2.4 - BackFromWheelM, 1e-12);
		HTS_CHECK_NEAR(E.Z, 1.9 + UpFromWheelM, 1e-12);
	}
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

HTS_TEST(Cockpit_Field_Of_View_Is_80_To_90_Degrees)
{
	HTS_CHECK(FovDeg >= 80.0 && FovDeg <= 90.0);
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
