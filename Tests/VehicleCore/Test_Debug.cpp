// Debug traces (run with --filter Debug --set trace=1 [--set slip=1 --set slope=0.3 --set cargo=12.8 --set secs=12 --set brakeAt=-1]): not part of the regular run unless the setting is given.
#include "HtsTest.h"
#include "Harness.h"

using namespace HtsVeh;

HTS_TEST(Debug_Trace_Start)
{
	if (HtsTest::Setting("trace").empty()) return;
	const double Slope = std::atof(HtsTest::Setting("slope", "0.30").c_str());
	Terrain G = SlopedGround(Slope);
	Rig R;
	InitKraz(R, G, 0, 0, 0, std::atof(HtsTest::Setting("cargo", "0").c_str()), std::atof(HtsTest::Setting("front", "0.436").c_str()), !HtsTest::Setting("slip").empty());
	R.In.bParkingBrake = true;
	R.Run(3.0);
	R.In.bParkingBrake = false;
	R.In.Throttle = 1.0;
	const int N = static_cast<int>(std::atof(HtsTest::Setting("secs", "12").c_str()) * 2);
	const double BrakeAt = std::atof(HtsTest::Setting("brakeAt", "-1").c_str());
	for (int I = 0; I < N; ++I)
	{
		R.Run(0.5);
		if (BrakeAt >= 0 && R.SpeedMs() >= BrakeAt) { R.In.Throttle = 0.0; R.In.Brake = 0.5; }
		const VehicleOut& O = R.Veh->Output();
		std::printf("    t %4.1f v %6.2f km/h gear %d rpm %5.0f slip %5.0f drive %7.0f N brake %6.0f N resist %7.0f grade %4.1f%% pitch %5.1f %s%s loads", R.Time, R.SpeedKmh(), O.Gear, O.EngineRpm, O.ClutchSlipRpm, O.DriveN, O.BrakeN, O.ResistN, O.GradePct, R.PitchDeg(), O.bShifting ? "SHIFT " : "", O.bWheelspin ? "SPIN " : "");
		for (int W = 0; W < 6; ++W) std::printf(" %.0fk%s", O.Wheels[W].Load / 1000.0, O.Wheels[W].bSpinning ? "*" : "");
		std::printf("\n");
	}
}
