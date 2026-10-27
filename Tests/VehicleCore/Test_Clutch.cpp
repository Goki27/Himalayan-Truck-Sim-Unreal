// The clutch pedal of the manual gearbox (DriverInput::Clutch, the automated clutch: Test_ManualClutch.cpp has the driver's). Producer 2026-10-27: a gear change only while the clutch is pressed, and during it the drive is released (torque cut, the engine revs free
// with the throttle) like a real truck, re-engaging when the clutch comes up. The automatic gearbox has its own clutch: the pedal does nothing there. The game's Yak 6x4, flat ground.
#include "HtsTest.h"
#include "Harness.h"

using namespace HtsVeh;

namespace
{
	/** The Yak rolling at Kmh in Gear on a manual gearbox (or the automatic one), the throttle at Throttle; the gear is forced once. */
	void Setup(Rig& R, const Terrain& G, double Kmh, int Gear, bool bAuto, double Throttle)
	{
		InitGameYak(R, G, 0.0);
		R.B.V = V3(Kmh / 3.6, 0.0, 0.0);
		R.Veh->OnTeleport(Kmh / 3.6);
		R.In.bParkingBrake = false; R.In.bAutomatic = bAuto; R.In.ForceGear = Gear; R.In.Throttle = Throttle;
		R.Run(0.5);
		R.In.ForceGear = INT32_MIN;
		R.Run(1.0);
	}
}

HTS_TEST(Clutch_Held_On_The_Manual_Gearbox_Cuts_The_Drive_And_The_Engine_Revs_Free)
{
	const Terrain G = FlatGround();
	Rig Coupled, Open;
	Setup(Coupled, G, 36.0, 4, false, 0.8);
	Setup(Open, G, 36.0, 4, false, 0.8);
	const double RpmCoupled = Coupled.Veh->Output().EngineRpm;
	const double DriveCoupled = Coupled.Veh->Output().DriveN;
	HTS_CHECK(DriveCoupled > 1000.0);                                                 // pulling in gear
	const double SpeedBefore = Open.SpeedKmh();
	Open.In.Clutch = 1.0;
	Open.Run(1.5);
	const VehicleOut& O = Open.Veh->Output();
	HTS_CHECK_MSG(std::fabs(O.DriveN) < 300.0, "the drive with the clutch held: " + HtsTest::Show(O.DriveN) + " N");                  // torque cut
	HTS_CHECK(O.EngineRpm > RpmCoupled + 200.0 || O.EngineRpm > Open.S.RedlineRpm * 0.9);        // the throttle revs the free engine
	HTS_CHECK(!O.bShifting);                                                          // it is not a shift gap: the throttle is not cut
	HTS_CHECK(Open.SpeedKmh() < SpeedBefore);                                         // the truck coasts (the coupled one is still pulling)
	// the clutch comes up: the drive returns within a second and the engine comes back to the speed of the wheels
	Open.In.Clutch = 0.0;
	Open.Run(1.5);
	HTS_CHECK(Open.Veh->Output().DriveN > 500.0);
	HTS_CHECK(Open.Veh->Output().EngineRpm < RpmCoupled * 1.5);
}

HTS_TEST(Clutch_Does_Nothing_On_The_Automatic_Gearbox)
{
	const Terrain G = FlatGround();
	Rig A, B;
	Setup(A, G, 36.0, 4, true, 0.8);
	Setup(B, G, 36.0, 4, true, 0.8);
	B.In.Clutch = 1.0;
	A.Run(1.5); B.Run(1.5);
	HTS_CHECK_NEAR(A.SpeedKmh(), B.SpeedKmh(), 0.2);
	HTS_CHECK(B.Veh->Output().DriveN > 500.0);
}

HTS_TEST(Clutch_At_A_Standstill_The_Truck_Stays_And_The_Engine_Revs_Then_It_Pulls_Away_On_Release)
{
	const Terrain G = FlatGround();
	Rig R;
	InitGameYak(R, G, 0.0);
	R.In.bParkingBrake = false; R.In.bAutomatic = false; R.In.ForceGear = 1; R.In.Throttle = 0.0; R.In.Clutch = 1.0;
	R.Run(1.0);
	R.In.ForceGear = INT32_MIN;
	R.In.Throttle = 1.0;
	R.Run(2.0);
	HTS_CHECK(R.SpeedKmh() < 0.5);                                                    // in gear, the clutch down: it does not move
	HTS_CHECK(R.Veh->Output().EngineRpm > R.S.IdleRpm * 1.5);                          // and the engine revs
	R.In.Throttle = 0.4;
	R.In.Clutch = 0.0;
	R.Run(4.0);
	HTS_CHECK(R.SpeedKmh() > 2.0);                                                    // the clutch up: it pulls away
}

HTS_TEST(Clutch_Hostile_Taps_Never_Break_The_Drive)
{
	// the pedal flicked every few frames at speed and at a standstill: the numbers stay finite, the truck keeps its gear
	const Terrain G = FlatGround();
	Rig R;
	Setup(R, G, 30.0, 3, false, 0.6);
	for (int I = 0; I < 120 * 6; ++I) { R.In.Clutch = (I / 7) % 2 == 0 ? 1.0 : 0.0; R.Step(); const VehicleOut& O = R.Veh->Output(); HTS_CHECK(std::isfinite(O.EngineRpm) && std::isfinite(O.SpeedMs) && std::isfinite(O.DriveN)); }
	HTS_CHECK(R.Veh->Output().Gear == 3);
	HTS_CHECK(R.Veh->Output().EngineRpm >= 0.0);
}
