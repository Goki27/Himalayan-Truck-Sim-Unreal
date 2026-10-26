// The producer's hands-free climb of 2026-10-26 (scratch/climb_test.log: the Yak 6x4 flatbed, empty, full throttle, no steering, Kathgodam road at 1237 / 4006), replayed with the game's spec
// (catalogue numbers, the feel profile, slip driveline, traction control and hill-start assist on, as HtsVehicleSim builds it).
#include "HtsTest.h"
#include "Harness.h"

using namespace HtsVeh;

namespace
{
	Spec GameYak()
	{
		Spec S = MakeKrazSpec(true);
		S.bTractionControl = true;
		S.bHillStartAssist = true;
		ApplyFeel(S, FeelProfile());
		return S;
	}

	void Line(const Rig& R)
	{
		const VehicleOut& O = R.Veh->Output();
		std::printf("    t %5.2f v %6.2f km/h gear %d rpm %5.0f drive %7.0f N brake %6.0f N resist %6.0f N tc %.2f%s loads", R.Time, R.SpeedKmh(), O.Gear, O.EngineRpm, O.DriveN, O.BrakeN, O.ResistN, O.TractionControl, O.bWheelspin ? " SPIN" : "");
		for (const WheelOut& W : O.Wheels) std::printf(" %.0fk", W.Load / 1000.0);
		std::printf("\n");
	}
}

// ---- the log's launch (t 2.1-6.9 s): full throttle on 7 % after rolling back, the engine held at 887 rpm, "drive 104627 N brake 11181 N" and the truck stood still until the hill-start hold gave up after 4 s.
// The hold brakes only the force the drive still misses, but a driven wheel the drive had released was caught again by the brake-overshoot rule of the slip driveline (a held wheel's speed is exactly 0, and
// 0 x the new speed passed as "crossed zero"), so no braked driven wheel could ever start to turn.
HTS_TEST(PlayLog_Yak_Pulls_Away_At_Once_On_7_Percent_With_The_Hill_Hold)
{
	for (const bool bNoPark : { true, false })
	{
		Terrain G = SlopedGround(0.07);
		Rig R;
		const Spec S = GameYak();
		R.Init(S, 12700.0, CogFromFrontShare(S, 0.37, 1.25), G, 0, 0, 0);
		R.In.bParkingBrake = !bNoPark;            // the log: the truck was put down without the parking brake (it rolled back at 0.7 m/s there, here it stays put)
		R.Run(2.0);
		R.In.bParkingBrake = false;
		R.In.Throttle = 1.0;
		double StandWithDrive = 0.0, MaxBrakeWhileStanding = 0.0, MaxDrive = 0.0;
		for (int I = 0; I < 120 * 6; ++I)
		{
			R.Step();
			const VehicleOut& O = R.Veh->Output();
			if (std::fabs(O.SpeedMs) < 0.1 && O.DriveN > 2.0 * (O.BrakeN + std::max(0.0, O.ResistN))) { StandWithDrive += R.Dt; MaxBrakeWhileStanding = std::max(MaxBrakeWhileStanding, O.BrakeN); MaxDrive = std::max(MaxDrive, O.DriveN); }
			if (I % 60 == 59 && HtsTest::G.bVerbose) Line(R);
		}
		std::printf("    7 %% grade, %s: stood %.2f s with a drive over twice the brake and the load (largest drive %.0f N against %.0f N of brake), %.1f km/h after 6 s\n",
			bNoPark ? "put down without the parking brake" : "parked, then the throttle", StandWithDrive, MaxDrive, MaxBrakeWhileStanding, R.SpeedKmh());
		HTS_CHECK(StandWithDrive < 0.5);
		HTS_CHECK(R.SpeedKmh() > 8.0);
	}
}

// ---- the log's end (t 29-60 s, the same in every run): after the truck left the road (no steering) and came to rest with the middle left wheel over a dip (0.00 m / 0 kN), first gear, full throttle,
// 2010 rpm and a drive of about -200 N. That is the open differentials: every driven wheel gets the same torque, the unloaded one takes none, so none reaches the road; the traction control can only cut
// the throttle (it held the engine at about 2000 rpm). The locks (the player's lock aid puts them in on the wheelspin; the scripted test drive has no lock aid) drive it out. This pins that mechanism.
HTS_TEST(PlayLog_Yak_Hanging_Wheel_Stalls_With_Open_Diffs_And_Drives_Out_With_The_Locks)
{
	double Speed[2] = {}, Rpm[2] = {};
	for (int Lock = 0; Lock < 2; ++Lock)
	{
		Terrain G = FlatGround();
		// 5 % up (the log: 1 %), a 0.6 m hole under the middle left wheel (x -1.53, y -1.03) that runs 2 m forward: deeper than the balance beam of the tandem can follow (0.36 m between its two wheels;
		// over a 0.3 m dip the beam keeps the wheel on the road and the open differentials drive out, Test_Tandem.cpp). On 1 % the truck now gets out with open differentials too, by physics: the
		// automated box stands in its pull-away gear 3 (it was 1), and while the free wheel spins up (about a second) the open differentials give the grounded wheels the same torque, about 5 kN;
		// the truck creeps 0.3 m and the rear wheel rolls into the dip. On 5 % that push cannot climb: no traction with a hanging wheel is what this pins
		G.Height = [](double X, double Y)
		{
			const double Dx = X + 1.53 > 0.0 ? std::max(0.0, X + 1.53 - 2.0) : X + 1.53;
			const double D = std::sqrt(Dx * Dx + (Y + 1.03) * (Y + 1.03)) / 0.9;
			return 0.05 * X - (D >= 1.0 ? 0.0 : 0.6 * 0.5 * (1.0 + std::cos(Pi * D)));
		};
		Rig R;
		const Spec S = GameYak();
		R.Init(S, 12700.0, CogFromFrontShare(S, 0.37, 1.25), G, 0, 0, 0);
		R.In.bDiffLock = R.In.bInterAxleLock = Lock != 0;        // a driver puts the locks in before the pedal: the dog clutch does not go in while the hanging wheel spins
		R.In.bParkingBrake = true; R.Run(3.0); R.In.bParkingBrake = false;
		HTS_CHECK(R.Veh->Output().Wheels[2].Load < 1000.0);
		R.In.Throttle = 1.0;
		R.Run(15.0);
		if (HtsTest::G.bVerbose) Line(R);
		Speed[Lock] = R.SpeedKmh(); Rpm[Lock] = R.Veh->Output().EngineRpm;
	}
	std::printf("    middle left wheel over a 0.6 m hole on 5 %%, full throttle 15 s: open differentials %.1f km/h at %.0f rpm, locked %.1f km/h\n", Speed[0], Rpm[0], Speed[1]);
	HTS_CHECK(Speed[0] < 1.0);
	HTS_CHECK(Speed[1] > 15.0);
}
