// First scenario tests of the vehicle core: settle, acceleration, braking, holding a slope, a standing start on 30 %, steady turn.
// The numbers of the first drive in Docs/DRIVING.md (unladen KrAZ: 11 km/h after 2.5 s, 21 after 5.5 s, 33 after 10 s on a flat road; braking at 0.5 stops 9 m/s in 3 s)
// are the baseline the legacy model was tuned to; the checks use wide bands where the model was never measured.
#include "HtsTest.h"
#include "Harness.h"

using namespace HtsVeh;

namespace
{
	void Settle(Rig& R, double Seconds = 3.0)
	{
		R.In.bParkingBrake = true;
		R.Run(Seconds);
	}
}

HTS_TEST(Core_Math_RotationRoundTrip)
{
	Mat3 M = Mat3::FromYaw(0.7);
	const V3 L(1.0, -2.0, 3.0);
	const V3 W = M.Rotate(L);
	const V3 Back = M.Unrotate(W);
	HTS_CHECK_NEAR(Back.X, L.X, 1e-12);
	HTS_CHECK_NEAR(Back.Y, L.Y, 1e-12);
	HTS_CHECK_NEAR(Back.Z, L.Z, 1e-12);
	double Yaw, Pitch, Roll;
	M.ToYawPitchRoll(Yaw, Pitch, Roll);
	HTS_CHECK_NEAR(Yaw, 0.7, 1e-12);
	HTS_CHECK_NEAR(Pitch, 0.0, 1e-12);
	// positive yaw turns +X towards +Y, and right = Z x X
	HTS_CHECK(Dot(M.Right, V3(0, 1, 0)) > 0.7);
}

HTS_TEST(Core_StaticLoads_FrontShare)
{
	Terrain G = FlatGround();
	Rig R;
	InitKraz(R, G, 0, 0, 0, 0.0, YakFrontShare);
	Settle(R, 4.0);
	double Front = 0.0, Total = 0.0;
	for (int I = 0; I < R.Veh->NumWheels(); ++I) { const double L = R.Veh->Output().Wheels[I].Load; Total += L; if (I < 2) Front += L; }
	HTS_CHECK_NEAR(Total, R.MassKg * Gravity, 0.03 * R.MassKg * Gravity);
	HTS_CHECK_NEAR(Front / Total, YakFrontShare, 0.03);
}

HTS_TEST(Core_Settle_Flat)
{
	Terrain G = FlatGround();
	Rig R;
	InitKraz(R, G);
	Settle(R, 4.0);
	// standing on its springs: every wheel grounded, level, near-zero motion, no shimmer
	HTS_CHECK_EQ(R.Veh->Output().GroundedWheels, 6);
	HTS_CHECK(std::fabs(R.PitchDeg()) < 1.0);
	HTS_CHECK(std::fabs(R.RollDeg()) < 0.5);
	HTS_CHECK(R.B.V.Size() < 0.05);
	double MaxVz = 0.0, MaxW = 0.0;
	for (int I = 0; I < 120; ++I) { R.Step(); MaxVz = std::max(MaxVz, std::fabs(R.B.V.Z)); MaxW = std::max(MaxW, R.B.W.Size()); }
	HTS_CHECK_MSG(MaxVz < 0.01, std::to_string(MaxVz));
	HTS_CHECK_MSG(MaxW < 0.01, std::to_string(MaxW));
	for (int W = 0; W < 6; ++W) HTS_CHECK_NEAR(R.Veh->Output().Wheels[W].Compression, R.S.Axles[W / 2].Travel * 0.5, 0.04);
}

HTS_TEST(Core_Accel_Flat_Unladen)
{
	Terrain G = FlatGround();
	Rig R;
	InitKraz(R, G);
	Settle(R, 2.0);
	R.In.bParkingBrake = false;
	R.In.Throttle = 1.0;
	R.Run(2.5);
	const double V25 = R.SpeedKmh();
	R.Run(3.0);
	const double V55 = R.SpeedKmh();
	R.Run(4.5);
	const double V100 = R.SpeedKmh();
	std::printf("    accel flat: %.1f km/h at 2.5 s, %.1f at 5.5 s, %.1f at 10 s (Unreal drive: 11, 21, 33)\n", V25, V55, V100);
	// (derived, as Realism_Acceleration) 0.6-0.75 of the 259 kW at the wheels into the kinetic energy, a 1 s launch and 0.5 s per automated shift: 12-25 km/h at 2.5 s, 25-45 at 5.5 s, 40-62 at 10 s
	// (the Unreal drive of 2026-10-22 had a 0.9 s shift and an engine three times too heavy)
	HTS_CHECK(V25 > 10.0 && V25 < 25.0);
	HTS_CHECK(V55 > 25.0 && V55 < 45.0);
	HTS_CHECK(V100 > 40.0 && V100 < 62.0);
	HTS_CHECK(R.Veh->Output().GroundedWheels == 6);
}

HTS_TEST(Core_Brake_From_9ms)
{
	Terrain G = FlatGround();
	Rig R;
	InitKraz(R, G);
	Settle(R, 2.0);
	R.In.bParkingBrake = false;
	R.In.Throttle = 1.0;
	while (R.SpeedMs() < 9.0 && R.Time < 30.0) R.Step();
	R.In.Throttle = 0.0; R.In.Brake = 0.5;
	const double T0 = R.Time;
	while (R.SpeedMs() > 0.2 && R.Time < T0 + 20.0) R.Step();
	const double Stop = R.Time - T0;
	std::printf("    brake 0.5 from 9 m/s: stopped in %.1f s (Unreal drive: 3 s)\n", Stop);
	HTS_CHECK(Stop > 1.8 && Stop < 5.0);
}

HTS_TEST(Core_Hold_Parked_30pct)
{
	Terrain G = SlopedGround(0.30);
	Rig R;
	InitKraz(R, G);
	Settle(R, 3.0);
	const V3 P0 = R.B.Origin;
	R.Run(20.0);
	const double Moved = (R.B.Origin - P0).Size();
	std::printf("    parked on 30 %%: moved %.3f m in 20 s\n", Moved);
	HTS_CHECK(Moved < 0.10);
}

HTS_TEST(Core_StandingStart_30pct_Unladen)
{
	Terrain G = SlopedGround(0.30);
	Rig R;
	InitKraz(R, G);
	Settle(R, 3.0);
	R.In.bParkingBrake = false;
	R.In.Throttle = 1.0;
	R.Run(12.0);
	std::printf("    standing start on 30 %% unladen: %.1f km/h after 12 s, gear %d, %d wheels grounded\n", R.SpeedKmh(), R.Veh->Output().Gear, R.Veh->Output().GroundedWheels);
	HTS_CHECK(R.SpeedKmh() > 4.0);
	HTS_CHECK(R.Veh->Output().GroundedWheels >= 5);
}

HTS_TEST(Core_StandingStart_30pct_Laden)
{
	Terrain G = SlopedGround(0.30);
	Rig R;
	InitKraz(R, G, 0, 0, 0, YakCargoT);
	Settle(R, 3.0);
	R.In.bParkingBrake = false;
	R.In.Throttle = 1.0;
	R.Run(15.0);
	std::printf("    standing start on 30 %% with 12.8 t: %.1f km/h after 15 s, gear %d\n", R.SpeedKmh(), R.Veh->Output().Gear);
	HTS_CHECK(R.SpeedKmh() > 2.0);
}

HTS_TEST(Core_SteadyTurn_FullLock_Radius)
{
	Terrain G = FlatGround();
	Rig R;
	InitKraz(R, G);
	Settle(R, 2.0);
	R.In.bParkingBrake = false;
	R.In.Throttle = 0.5;
	R.In.Steer = 1.0;
	R.Run(14.0);
	// turn rate and speed over the next seconds give the radius of the path of the centre of gravity
	const double Yaw0 = R.YawDeg();
	const V3 P0 = R.B.Com;
	double Sp = 0.0; int N = 0;
	for (int I = 0; I < 120 * 4; ++I) { R.Step(); Sp += R.SpeedMs(); ++N; }
	double Dyaw = R.YawDeg() - Yaw0;
	while (Dyaw > 180) Dyaw -= 360;
	while (Dyaw < -180) Dyaw += 360;
	const double Omega = Deg2Rad(Dyaw) / 4.0;
	const double Radius = std::fabs(Omega) > 1e-3 ? (Sp / N) / std::fabs(Omega) : 1e9;
	std::printf("    full lock at %.1f m/s: yaw rate %.1f deg/s, path radius %.1f m (kinematic minimum about 7.7 m at the tandem)\n", Sp / N, Rad2Deg(Omega), Radius);
	(void)P0;
	HTS_CHECK(Radius > 6.0 && Radius < 60.0);
	HTS_CHECK(R.Veh->Output().GroundedWheels == 6);
}
