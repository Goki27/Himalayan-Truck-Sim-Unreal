// The camera must never go into the ground or through a wall (Vehicle/Core/HtsVehView.h, "camera guard"). Producer, 2026-10-27: "the camera goes INSIDE THE GROUND in vehicles during drives".
// Cause: the chase camera hangs 16 m behind the truck at a fixed height in the heading frame (no pitch), so on a descent of 20-27 % the road behind is 3.5-4.3 m higher than the truck and the
// camera is below it; the same in a sag curve, for the cinematic orbit and the roadside camera beside a cut slope. The pure part: how much to lift the camera (ground height under it + clearance),
// how much to pull it in when a sweep from the pivot hits a wall, and the follower that makes both smooth (rises at once, falls slowly: critically damped) without ever leaving the floor.
#include "HtsTest.h"
#include "Vehicle/Core/HtsVehView.h"

#include <functional>

using namespace HtsVeh;

namespace
{
	const double kPi = 3.14159265358979323846;
	const double Nan = std::nan("");
	const double Inf = HUGE_VAL;
}

// ---- the floor ------------------------------------------------------------------------------------------------------------------------------------------------------------------------

HTS_TEST(CamGround_Flat_Road_Needs_No_Lift)
{
	const Vec3 C = ChaseCameraPosition(Chase::DistanceM, Chase::PivotHeightM, Chase::PitchDeg);      // ~3 m up, 16 m behind
	HTS_CHECK_NEAR(FloorLift(C.Z, 0.0, true, CamGuard::ClearChaseM), 0.0, 1e-12);
	HTS_CHECK_NEAR(FloorLift(C.Z, 2.3, true, CamGuard::ClearChaseM), 0.0, 1e-12);          // the ground is 0.67 m under the camera: clearance 0.6 m is kept
}

HTS_TEST(CamGround_27_Percent_Descent_Lifts_The_Chase_Camera_Out_Of_The_Road)
{
	// the truck runs down a 27 % grade; the road behind it is higher: ground z = -0.27 x (x forward, the truck at 0)
	const Vec3 C = ChaseCameraPosition(Chase::DistanceM, Chase::PivotHeightM, Chase::PitchDeg);
	const double GroundUnderCamera = -0.27 * C.X;
	std::printf("    27 %% descent: camera z %.2f m, road under it %.2f m (the camera is %.2f m inside it)\n", C.Z, GroundUnderCamera, GroundUnderCamera - C.Z);
	HTS_CHECK(GroundUnderCamera > C.Z + 1.0);                       // the bug: the camera is under the road
	const double Lift = FloorLift(C.Z, GroundUnderCamera, true, CamGuard::ClearChaseM);
	HTS_CHECK_NEAR(Lift, GroundUnderCamera + CamGuard::ClearChaseM - C.Z, 1e-9);
	HTS_CHECK(C.Z + Lift >= GroundUnderCamera + CamGuard::ClearChaseM - 1e-9);
	HTS_CHECK(Lift < CamGuard::MaxLiftM);
	// the far chase camera (view 3, 24 m back) on the same grade
	const Vec3 F = Vec3{ -Views::ChaseFar.DistanceM * std::cos(Views::ChaseFar.PitchDeg * kPi / 180.0), 0, Views::ChaseFar.PivotHeightM + Views::ChaseFar.DistanceM * std::sin(Views::ChaseFar.PitchDeg * kPi / 180.0) };
	HTS_CHECK(FloorLift(F.Z, -0.27 * F.X, true, CamGuard::ClearChaseM) > 1.0);
}

HTS_TEST(CamGround_Sag_Curve_Needs_A_Lift_Behind_The_Bottom)
{
	// a sag: z = 0.02 x^2; at the bottom (x 0) the truck sits low, 16 m behind the ground is 5.1 m higher
	const Vec3 C = ChaseCameraPosition(Chase::DistanceM, Chase::PivotHeightM, Chase::PitchDeg);
	const double G = 0.02 * C.X * C.X;
	HTS_CHECK(FloorLift(C.Z, G, true, CamGuard::ClearChaseM) > 2.0);
}

HTS_TEST(CamGround_Cinematic_Orbit_Low_Point_On_A_Cross_Slope_Stays_Above_The_Ground)
{
	// view 7 circles the truck at 16 m, as low as 1.6 m above the truck's ground; the truck stands on a 27 % slope along the grade AND across it
	double MaxLift = 0.0;
	for (int I = 0; I <= 400; ++I)
	{
		const double T = Views::CinePeriodS * I / 400.0;
		const Vec3 Off = CinematicOffset(T);
		const double X = Views::CineTarget.X + Off.X, Y = Views::CineTarget.Y + Off.Y, Z = Views::CineTarget.Z + Off.Z;
		const double Ground = -0.27 * X + 0.27 * Y;                 // a plane tilted both ways
		const double Lift = FloorLift(Z, Ground, true, CamGuard::ClearChaseM);
		HTS_CHECK(Z + Lift >= Ground + CamGuard::ClearChaseM - 1e-9);
		MaxLift = std::fmax(MaxLift, Lift);
	}
	std::printf("    orbit on a double 27 %% slope: lift up to %.2f m\n", MaxLift);
	HTS_CHECK(MaxLift > 3.0 && MaxLift <= CamGuard::MaxLiftM);
}

HTS_TEST(CamGround_Bad_Numbers_And_A_Missing_Ground_Change_Nothing)
{
	HTS_CHECK_NEAR(FloorLift(3.0, 10.0, false, 0.6), 0.0, 1e-12);       // the trace found no ground: no change
	HTS_CHECK_NEAR(FloorLift(3.0, Nan, true, 0.6), 0.0, 1e-12);
	HTS_CHECK_NEAR(FloorLift(Nan, 10.0, true, 0.6), 0.0, 1e-12);
	HTS_CHECK_NEAR(FloorLift(3.0, Inf, true, 0.6), 0.0, 1e-12);          // an infinite ground is a bad trace, not a wall to the sky
	HTS_CHECK_NEAR(FloorLift(3.0, -Inf, true, 0.6), 0.0, 1e-12);
	HTS_CHECK_NEAR(FloorLift(3.0, 10.0, true, Nan), 0.0, 1e-12);
	HTS_CHECK_NEAR(FloorLift(3.0, 10.0, true, -5.0), FloorLift(3.0, 10.0, true, 0.0), 1e-12);        // a negative clearance counts as none
	// a ground far above (a bridge deck or a tree top hit by the trace) is capped, the camera never flies off
	HTS_CHECK_NEAR(FloorLift(3.0, 500.0, true, 0.6), CamGuard::MaxLiftM, 1e-12);
	HTS_CHECK(FloorLift(3.0, 1e300, true, 0.6) <= CamGuard::MaxLiftM);
}

HTS_TEST(CamGround_Clearances_By_View)
{
	HTS_CHECK_NEAR(ClearanceForView(2), 0.6, 1e-12);
	HTS_CHECK_NEAR(ClearanceForView(3), 0.6, 1e-12);
	HTS_CHECK_NEAR(ClearanceForView(5), 0.6, 1e-12);
	HTS_CHECK_NEAR(ClearanceForView(6), 0.6, 1e-12);
	HTS_CHECK_NEAR(ClearanceForView(7), 0.6, 1e-12);
	HTS_CHECK_NEAR(ClearanceForView(4), 0.4, 1e-12);                    // the bumper camera is low on purpose
	HTS_CHECK(ClearanceForView(1) > 0.0 && ClearanceForView(1) <= 0.4);   // the eye in the cab: a little
	HTS_CHECK_NEAR(ClearanceForView(99), 0.6, 1e-12);                   // a bad index gets the safe default
	// only the cockpit and the bumper are exempt from the wall sweep
	for (int V : { 2, 3, 5, 6, 7 }) HTS_CHECK(ViewSweeps(V));
	HTS_CHECK(!ViewSweeps(1));
	HTS_CHECK(!ViewSweeps(4));
}

// ---- the wall sweep ------------------------------------------------------------------------------------------------------------------------------------------------------------------

HTS_TEST(CamGround_Wall_Pulls_The_Camera_In_And_Keeps_A_Margin)
{
	HTS_CHECK_NEAR(PullInNeeded(false, 0.0, 16.0), 0.0, 1e-12);                      // no hit: no pull
	HTS_CHECK_NEAR(PullInNeeded(true, 9.0, 16.0), 16.0 - (9.0 - CamGuard::SweepMarginM), 1e-9);     // a wall at 9 m: the camera stops a margin before it
	HTS_CHECK_NEAR(PullInNeeded(true, 16.0, 16.0), CamGuard::SweepMarginM, 1e-9);        // a wall AT the camera: it backs off by the margin
	HTS_CHECK(PullInNeeded(true, 16.0, 16.0) >= 0.0);
	HTS_CHECK_NEAR(PullInNeeded(true, 30.0, 16.0), 0.0, 1e-12);                      // a hit beyond the camera
	// a wall close behind the truck (1.5 m from the pivot): the camera never comes closer than the minimum length (it would sit in the truck)
	const double P = PullInNeeded(true, 1.5, 16.0);
	HTS_CHECK_NEAR(16.0 - P, CamGuard::MinArmLenM, 1e-9);
	HTS_CHECK(CamGuard::MinArmLenM >= 3.0);                                           // 3 m in the chase views (2026-10-27: the camera was pulled onto the truck body)
}

HTS_TEST(CamGround_Wall_Bad_Numbers_Never_Pull_Or_Flip_The_Camera)
{
	HTS_CHECK_NEAR(PullInNeeded(true, Nan, 16.0), 0.0, 1e-12);
	HTS_CHECK_NEAR(PullInNeeded(true, -3.0, 16.0), 0.0, 1e-12);                      // a start-in-geometry sweep reports nothing usable: no change
	HTS_CHECK_NEAR(PullInNeeded(true, Inf, 16.0), 0.0, 1e-12);
	HTS_CHECK_NEAR(PullInNeeded(true, 5.0, Nan), 0.0, 1e-12);
	HTS_CHECK_NEAR(PullInNeeded(true, 5.0, 1.0), 0.0, 1e-12);                        // an arm shorter than the minimum is not made shorter
	// the position after a pull: along the same line, never past the pivot
	const Vec3 Pivot{ 0, 0, 2 }, Cam3{ -16, 0, 3 };
	const Vec3 Q = PullPosition(Pivot, Cam3, 7.0);
	const double L0 = std::sqrt(16.0 * 16.0 + 1.0), L1 = std::sqrt(Q.X * Q.X + (Q.Z - 2) * (Q.Z - 2));
	HTS_CHECK_NEAR(L1, L0 - 7.0, 1e-9);
	HTS_CHECK_NEAR(Q.X / (Q.Z - 2.0), Cam3.X / (Cam3.Z - 2.0), 1e-9);               // the same direction
	const Vec3 R = PullPosition(Pivot, Cam3, 1000.0);
	HTS_CHECK(std::sqrt(R.X * R.X + (R.Z - 2) * (R.Z - 2)) >= 0.4 - 1e-9);                  // never into the pivot
	const Vec3 S = PullPosition(Pivot, Cam3, Nan);
	HTS_CHECK_NEAR(S.X, Cam3.X, 1e-12);
	const Vec3 Same = PullPosition(Pivot, Pivot, 3.0);                                // a camera on its pivot: nothing to pull, no NaN
	HTS_CHECK(std::isfinite(Same.X) && std::isfinite(Same.Y) && std::isfinite(Same.Z));
}

// ---- the follower -------------------------------------------------------------------------------------------------------------------------------------------------------------------

HTS_TEST(CamGround_Follower_Rises_At_Once_And_Never_Leaves_The_Floor)
{
	HoldFollower F;
	HTS_CHECK_NEAR(F.Update(0.0, 0.016), 0.0, 1e-12);
	HTS_CHECK_NEAR(F.Update(2.0, 0.016), 2.0, 1e-12);                                // the floor rises: the camera is on it in the same frame
	HTS_CHECK(F.Update(2.5, 0.016) >= 2.5);
	// random walk of the floor: the output is never under it
	unsigned S = 12345;
	auto Rnd = [&]() { S = S * 1664525u + 1013904223u; return (S >> 8) / 16777216.0; };
	double Raw = 1.0;
	for (int I = 0; I < 20000; ++I)
	{
		Raw = std::fmin(CamGuard::MaxLiftM, std::fmax(0.0, Raw + (Rnd() - 0.5) * 0.3));
		const double Dt = 0.002 + Rnd() * 0.03;
		HTS_CHECK(F.Update(Raw, Dt) >= Raw - 1e-12);
	}
}

HTS_TEST(CamGround_Follower_Falls_Slowly_Critically_Damped_No_Undershoot)
{
	HoldFollower F;
	F.Update(2.0, 0.016);
	double Prev = 2.0;
	double At01 = 0.0, At05 = 0.0, At10 = 0.0, At30 = 0.0;
	for (int I = 1; I <= 300; ++I)
	{
		const double V = F.Update(0.0, 0.01);
		HTS_CHECK(V <= Prev + 1e-12);                                // monotone fall: no bounce
		HTS_CHECK(V >= 0.0);                                         // never under the floor (0), no swing through it
		Prev = V;
		if (I == 10) At01 = V; if (I == 50) At05 = V; if (I == 100) At10 = V; if (I == 300) At30 = V;
	}
	std::printf("    fall from 2 m: %.2f after 0.1 s, %.2f after 0.5 s, %.2f after 1 s, %.3f after 3 s\n", At01, At05, At10, At30);
	HTS_CHECK(At01 > 1.5);                                           // not a pop: after a tenth of a second it is still up
	HTS_CHECK(At05 > 0.2 && At05 < 1.0);
	HTS_CHECK(At10 < 0.3);
	HTS_CHECK(At30 < 0.01);                                          // and it settles
}

HTS_TEST(CamGround_Follower_Result_Does_Not_Depend_On_The_Frame_Rate)
{
	auto Run = [](double Dt)
	{
		HoldFollower F;
		F.Update(2.0, 0.016);
		double V = 0.0;
		for (double T = 0.0; T < 0.5 - 1e-9; T += Dt) V = F.Update(0.0, Dt);
		return V;
	};
	const double V60 = Run(1.0 / 60.0), V30 = Run(1.0 / 30.0), V144 = Run(1.0 / 144.0), V10 = Run(0.1);
	std::printf("    after 0.5 s: 144 Hz %.3f, 60 Hz %.3f, 30 Hz %.3f, 10 Hz %.3f\n", V144, V60, V30, V10);
	HTS_CHECK_NEAR(V60, V144, 0.05);
	HTS_CHECK_NEAR(V30, V144, 0.08);
	HTS_CHECK_NEAR(V10, V144, 0.15);
}

HTS_TEST(CamGround_Follower_Bad_Input_Never_Explodes)
{
	HoldFollower F;
	F.Update(3.0, 0.016);
	for (double Dt : { Nan, -1.0, 0.0, 1e9, 1e-15, Inf })
	{
		const double V = F.Update(1.0, Dt);
		HTS_CHECK(std::isfinite(V) && V >= 1.0 - 1e-12 && V <= CamGuard::MaxLiftM);
	}
	for (double Raw : { Nan, -5.0, Inf, 1e300 })
	{
		const double V = F.Update(Raw, 0.016);
		HTS_CHECK(std::isfinite(V) && V >= 0.0 && V <= CamGuard::MaxLiftM);
	}
	F.Reset();
	HTS_CHECK_NEAR(F.Update(0.0, 0.016), 0.0, 1e-12);
}

// ---- the whole thing on a recorded-style drive ---------------------------------------------------------------------------------------------------------------------------------

namespace
{
	// ground height along the road (x metres from the start): flat, a 27 % descent for 120 m, a sag at the bottom, flat again
	double Road(double X)
	{
		if (X < 0.0) return 0.0;
		if (X < 120.0) return -0.27 * X;
		const double Bottom = -0.27 * 120.0;
		const double D = X - 120.0;
		return D < 30.0 ? Bottom + 0.27 * D * D / 60.0 : Bottom + 0.27 * 15.0 + 0.27 * (D - 30.0);       // the grade eases out over 30 m, then a 27 % climb
	}
}

HTS_TEST(CamGround_Descent_Drive_Camera_Never_In_The_Ground_And_Never_Pops)
{
	CameraFloorState Guard;
	const Vec3 Nominal = ChaseCameraPosition(Chase::DistanceM, Chase::PivotHeightM, Chase::PitchDeg);
	double MaxLift = 0.0, MaxStep = 0.0, PrevZ = 0.0, MinClear = 1e9;
	const double Dt = 1.0 / 60.0, Speed = 8.0;
	bool bFirst = true;
	for (double X = -20.0; X < 190.0; X += Speed * Dt)
	{
		const double TruckZ = Road(X);
		const double CamX = X + Nominal.X;
		const double CamZ = TruckZ + Nominal.Z;
		const double Final = Guard.Lifted(CamZ, Road(CamX), true, 2, Dt);
		const double Z = CamZ + Final;
		MinClear = std::fmin(MinClear, Z - Road(CamX));
		MaxLift = std::fmax(MaxLift, Final);
		if (!bFirst) MaxStep = std::fmax(MaxStep, std::fabs(Z - PrevZ - (Road(CamX) - Road(CamX - Speed * Dt))));       // the camera's own motion beyond the ground's
		PrevZ = Z; bFirst = false;
	}
	std::printf("    descent drive: max lift %.2f m, lowest clearance %.2f m, biggest extra step %.3f m per frame\n", MaxLift, MinClear, MaxStep);
	HTS_CHECK(MinClear >= CamGuard::ClearChaseM - 1e-9);                  // never in the ground
	HTS_CHECK(MaxLift > 1.5 && MaxLift <= CamGuard::MaxLiftM);
	HTS_CHECK(MaxStep < 0.15);                                       // no pop: it moves with the road, not by jumps
}

HTS_TEST(CamGround_Lift_Is_Zero_And_Stays_Zero_On_A_Flat_Road)
{
	CameraFloorState Guard;
	for (int I = 0; I < 600; ++I) HTS_CHECK_NEAR(Guard.Lifted(3.0, 0.0, true, 2, 1.0 / 60.0), 0.0, 1e-12);
}

HTS_TEST(CamGround_Missing_Ground_Holds_The_Smoothing_Not_A_Jump)
{
	CameraFloorState Guard;
	Guard.Lifted(3.0, 5.0, true, 2, 0.016);                          // lifted by 2.6 m
	const double Next = Guard.Lifted(3.0, 0.0, false, 2, 0.016);     // the trace misses once (a hole in the world): the camera does not drop at once
	HTS_CHECK(Next > 2.0);
	HTS_CHECK(Next <= CamGuard::MaxLiftM);
}

HTS_TEST(CamGround_Follower_Maximum_Is_Configurable_For_The_Pull_In)
{
	// the pull-in of a 16 m arm can be 13.5 m, more than the 8 m cap of a lift: the pull-in follower has its own maximum
	HoldFollower Pull(30.0);
	HTS_CHECK_NEAR(Pull.Update(13.5, 0.016), 13.5, 1e-12);
	HTS_CHECK_NEAR(Pull.Update(500.0, 0.016), 30.0, 1e-12);
	HoldFollower Lift;                                                // the default is the lift cap
	HTS_CHECK_NEAR(Lift.Update(13.5, 0.016), CamGuard::MaxLiftM, 1e-12);
	HoldFollower Bad(Nan);                                            // a bad maximum falls back to the default
	HTS_CHECK_NEAR(Bad.Update(50.0, 0.016), CamGuard::MaxLiftM, 1e-12);
	HoldFollower Neg(-4.0);
	HTS_CHECK_NEAR(Neg.Update(50.0, 0.016), CamGuard::MaxLiftM, 1e-12);
}

// ---- 2026-10-27, the first Play of the guard: the camera was pulled onto the truck's own cargo side --------------------------------------------------------------------------------------------

HTS_TEST(CamGround_A_Hit_Near_The_Pivot_Is_The_Vehicles_Own_Body_And_Moves_Nothing)
{
	// the sweep starts inside the truck: anything it meets within a metre of the pivot is a part of the vehicle or its load, never a wall of the world
	HTS_CHECK_NEAR(PullInNeeded(true, 0.2, 16.0), 0.0, 1e-12);
	HTS_CHECK_NEAR(PullInNeeded(true, 0.99, 16.0), 0.0, 1e-12);
	HTS_CHECK(PullInNeeded(true, 1.0, 16.0) > 0.0);
	HTS_CHECK_NEAR(CamGuard::OwnBodyM, 1.0, 1e-12);
	// the same for every arm length of the views
	for (double Len : { 12.0, 14.5, 16.0, 24.0 }) HTS_CHECK_NEAR(PullInNeeded(true, 0.2, Len), 0.0, 1e-12);
}

HTS_TEST(CamGround_The_Pull_In_Never_Exceeds_The_Arm_And_Leaves_The_Minimum)
{
	for (double Len : { 3.5, 8.0, 16.0, 24.0, 60.0 })
		for (double Hit : { 1.0, 1.5, 3.0, 8.0, 15.0, 23.0, 50.0 })
		{
			const double P = PullInNeeded(true, Hit, Len);
			HTS_CHECK(P >= 0.0 && P <= Len - CamGuard::MinArmLenM + 1e-9);       // never past the minimum arm
		}
	// a lagging camera (after a teleport it hangs far behind the truck) is capped at the arm: the sweep length is the arm, not the distance the camera lags
	HTS_CHECK_NEAR(SweepLength(16.0, 45.0), 16.5, 1e-9);
	HTS_CHECK_NEAR(SweepLength(16.0, 10.0), 10.0, 1e-9);
	HTS_CHECK_NEAR(SweepLength(Nan, 10.0), 10.0, 1e-9);
	HTS_CHECK_NEAR(SweepLength(16.0, Nan), 0.0, 1e-12);
	HTS_CHECK_NEAR(SweepLength(16.0, -4.0), 0.0, 1e-12);
}

HTS_TEST(CamGround_Only_A_Steep_Surface_Is_A_Wall_The_Road_Behind_Is_The_Floors_Business)
{
	// on a descent the road behind the truck rises into the line from the pivot to the camera: the sweep hit the ROAD and pulled the camera in. A hit whose surface faces up is ground: the floor
	// lifts the camera over it, the sweep leaves it alone
	HTS_CHECK(!IsWallNormal(1.0));                                  // flat road
	HTS_CHECK(!IsWallNormal(0.9636));                               // a 27 % grade (normal z = 1 / sqrt(1 + 0.27^2))
	HTS_CHECK(!IsWallNormal(0.8));                                  // a steep road, a 37 degree bank
	HTS_CHECK(!IsWallNormal(-1.0 * 0.0 + 0.61));
	HTS_CHECK(IsWallNormal(0.0));                                   // a wall
	HTS_CHECK(IsWallNormal(0.3));                                   // a cut slope of 70 degrees
	HTS_CHECK(IsWallNormal(-0.5));                                  // an overhang, a tunnel roof, the underside of a bridge
	HTS_CHECK(IsWallNormal(-1.0));
	HTS_CHECK(!IsWallNormal(Nan));                                  // no usable normal: not a wall, nothing moves
	HTS_CHECK(!IsWallNormal(Inf));
	HTS_CHECK(CamGuard::WallNormalMaxZ > 0.4 && CamGuard::WallNormalMaxZ < 0.7);
}

HTS_TEST(CamGround_Order_Ground_First_Then_The_Sweep_To_The_Lifted_Camera)
{
	// the line from the pivot to the camera ABOVE the road clears a constant 27 % grade all the way; the line to the unlifted camera dips into it
	const Vec3 Pivot{ 0, 0, 1.3 };
	const Vec3 Cam3 = ChaseCameraPosition(Chase::DistanceM, Chase::PivotHeightM, Chase::PitchDeg);
	auto Clearance = [&](double LiftM)
	{
		double Min = 1e9;
		for (int I = 0; I <= 100; ++I)
		{
			const double T = I / 100.0;
			const double X = Pivot.X + (Cam3.X - Pivot.X) * T, Z = Pivot.Z + (Cam3.Z + LiftM - Pivot.Z) * T;
			Min = std::fmin(Min, Z - (-0.27 * X));              // the road behind the truck on a descent: higher with every metre
		}
		return Min;
	};
	const double Lift = FloorLift(Cam3.Z, -0.27 * Cam3.X, true, CamGuard::ClearChaseM);
	HTS_CHECK(Clearance(0.0) < 0.25);                              // the old order: the sweep ran into the road (sphere radius 0.25 m)
	HTS_CHECK(Clearance(Lift) > CamGuard::SweepRadiusM);            // the new order: clear
}
