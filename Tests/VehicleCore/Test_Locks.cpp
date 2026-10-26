// The differential locks as a truck has them: the driver asks (a switch; the game's lock aid asks for him when a driven wheel spins or hangs at crawl speed), an air cylinder pushes a dog clutch in,
// which takes about half a second and only goes in while the two sides turn at nearly the same speed; above about 40 km/h the lock drops out (memory: driver handbooks of MAN, Volvo; not a cited
// number). Before 2026-10-26 the lock was in the instant it was asked for, at any speed and any wheel spin, and the scripted and route drives of the editor never asked for it at all.
#include "HtsTest.h"
#include "Harness.h"
#include "Vehicle/Core/HtsVehAutopilot.h"

using namespace HtsVeh;

HTS_TEST(Locks_Take_Half_A_Second_To_Go_In)
{
	Terrain G = FlatGround();
	Rig R;
	InitGameYak(R, G, 0.0);
	R.In.bParkingBrake = true;
	R.Run(1.0);
	R.In.bDiffLock = R.In.bInterAxleLock = true;
	double InAt = -1.0, InterAt = -1.0;
	const double T0 = R.Time;
	while (R.Time < T0 + 3.0)
	{
		R.Step();
		if (InAt < 0.0 && R.Veh->Output().bDiffLockIn) InAt = R.Time - T0;
		if (InterAt < 0.0 && R.Veh->Output().bInterAxleLockIn) InterAt = R.Time - T0;
	}
	std::printf("    standing, both locks asked for: cross-axle in after %.2f s, inter-axle after %.2f s\n", InAt, InterAt);
	HTS_CHECK(InAt >= 0.4 && InAt <= 1.0);
	HTS_CHECK(InterAt >= 0.4 && InterAt <= 1.0);
	R.In.bDiffLock = R.In.bInterAxleLock = false;
	R.Run(0.5);
	HTS_CHECK(!R.Veh->Output().bDiffLockIn && !R.Veh->Output().bInterAxleLockIn);
}

HTS_TEST(Locks_Drop_Out_At_Speed_And_Do_Not_Go_In_Fast)
{
	Terrain G = FlatGround();
	Rig R;
	InitGameYak(R, G, 0.0);
	R.In.bParkingBrake = false;
	R.In.bDiffLock = R.In.bInterAxleLock = true;
	R.In.Throttle = 1.0;
	bool bInSlow = false, bInFast = false;
	while (R.Time < 60.0 && R.SpeedKmh() < 60.0)
	{
		R.Step();
		if (R.SpeedKmh() > 2.0 && R.SpeedKmh() < 20.0) bInSlow |= R.Veh->Output().bDiffLockIn;
		if (R.SpeedKmh() > 45.0) bInFast |= R.Veh->Output().bDiffLockIn;
	}
	std::printf("    pulling away with both locks asked for: in at walking pace %d, still in above 45 km/h %d (%.0f km/h reached)\n", bInSlow ? 1 : 0, bInFast ? 1 : 0, R.SpeedKmh());
	HTS_CHECK(bInSlow);
	HTS_CHECK(!bInFast);
	// asked for at 60 km/h: does not go in
	R.Run(2.0);
	HTS_CHECK(!R.Veh->Output().bDiffLockIn);
}

HTS_TEST(Locks_Go_In_Only_When_The_Sides_Turn_Together)
{
	// laden on 15 %, ice under the left wheels: the left wheels spin away with open differentials; the lock is asked for in the middle of the spin. The dog clutch waits until the two sides are within
	// a few rad/s (the traction control cuts the throttle and the spinning wheel slows), then goes in and the truck climbs
	Terrain G = SlopedGround(0.15);
	G.Mu = [](double, double Y) { return Y < 0.0 ? 0.12 : 1.0; };
	Rig R;
	InitGameYak(R, G, YakCargoT);
	R.In.bParkingBrake = true; R.Run(1.0); R.In.bParkingBrake = false;
	R.In.Throttle = 1.0;
	R.Run(1.5);
	R.In.bDiffLock = R.In.bInterAxleLock = true;
	double DiffAtEngage = -1.0, InAt = -1.0, MaxDiffBefore = 0.0;
	const double T0 = R.Time;
	const int32_t Ml = 2, Mr = 3;               // the middle axle's wheels
	double PrevL = 0.0, PrevR = 0.0;
	const double X0 = R.B.Origin.X;
	while (R.Time < T0 + 10.0)        // 10 s: later the truck, with no hand on the wheel, yaws onto the ice (the grip of one side turns it) and slides back; a driver steers against it
	{
		R.Step();
		const VehicleOut& O = R.Veh->Output();
		const double Wl = O.Wheels[Ml].SpinAngle, Wr = O.Wheels[Mr].SpinAngle;
		const double Dw = std::fabs((Wl - PrevL) - (Wr - PrevR)) / R.Dt;
		PrevL = Wl; PrevR = Wr;
		if (InAt < 0.0) MaxDiffBefore = std::max(MaxDiffBefore, R.Time - T0 > 0.1 ? Dw : 0.0);
		if (InAt < 0.0 && O.bDiffLockIn) { InAt = R.Time - T0; DiffAtEngage = Dw; }
	}
	std::printf("    laden, 15 %%, ice on the left: lock asked for while spinning (up to %.1f rad/s between the sides), in after %.2f s at %.1f rad/s; %.1f km/h and %.1f m up the grade after 10 s\n", MaxDiffBefore, InAt, DiffAtEngage, R.SpeedKmh(), R.B.Origin.X - X0);
	HTS_CHECK(InAt > 0.0 && InAt < 8.0);
	HTS_CHECK(DiffAtEngage < 4.5);
	HTS_CHECK(R.SpeedKmh() > 3.0);
	HTS_CHECK(R.B.Origin.X - X0 > 3.0);
}

HTS_TEST(Locks_The_Drivers_Aid)
{
	// the rule a driver follows (the pawn's lock aid for the player, the route drive and the scripted drive use the same one): a driven wheel spins, or a wheel hangs with the engine revving, at crawl
	// speed with the pedal down: both locks in for at least 3 s; out again above 5 m/s
	LockAid A;
	const double Dt = 1.0 / 60.0;
	HTS_CHECK(!A.Update(Dt, 0.5, 1.0, false, 6, 6, 1500.0));
	HTS_CHECK(A.Update(Dt, 0.5, 1.0, true, 6, 6, 1500.0));                    // a spinning wheel
	bool bStill = true;
	for (int I = 0; I < 150; ++I) bStill &= A.Update(Dt, 2.0, 1.0, false, 6, 6, 1500.0);   // 2.5 s without spin: still in
	HTS_CHECK(bStill);
	for (int I = 0; I < 60; ++I) A.Update(Dt, 2.0, 1.0, false, 6, 6, 1500.0);
	HTS_CHECK(!A.Update(Dt, 2.0, 1.0, false, 6, 6, 1500.0));                  // out 3 s after the last spin
	HTS_CHECK(A.Update(Dt, 0.1, 1.0, false, 5, 6, 1800.0));                   // a wheel hangs, the engine revs
	HTS_CHECK(!A.Update(Dt, 6.0, 1.0, true, 6, 6, 1500.0));                   // rolling above 5 m/s: out
	LockAid B;
	HTS_CHECK(!B.Update(Dt, 0.5, 0.2, true, 6, 6, 1500.0));                   // no pedal: no lock
	HTS_CHECK(!B.Update(Dt, std::nan(""), 1.0, true, 6, 6, 1500.0));          // a broken speed: no lock
}
