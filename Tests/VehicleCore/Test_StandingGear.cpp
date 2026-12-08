// A standing automatic picks its pull-away gear once and keeps it (the producer's drive, 2026-12-08: the box flipped 1-2-1 for the whole session, the gear-change recording and
// the air puff looping from the moment the game opened).
#include "HtsTest.h"
#include "Harness.h"

#include <cstdio>

using namespace HtsVeh;

namespace
{
	/** Gear changes counted over Seconds after 3 s to settle, standing on the parking brake with no pedal. */
	int StandingShifts(Rig& R, double Seconds)
	{
		R.Run(3.0);
		int Last = R.Veh->Output().Gear, N = 0;
		for (double End = R.Time + Seconds; R.Time < End;)
		{
			R.Step();
			const int G = R.Veh->Output().Gear;
			if (G != Last) { ++N; Last = G; }
		}
		return N;
	}
}

HTS_TEST(StandingGear_The_Automatic_Does_Not_Hunt_At_A_Standstill)
{
	int Worst = 0;
	double WorstGrade = 0.0, WorstCargo = 0.0;
	bool bWorstRun = false;
	for (const double Cargo : { 0.0, 5.0, TahrCargoT })
		for (const bool bEngine : { true, false })
			for (int I = -48; I <= 48; ++I)
			{
				const double Grade = I * 0.0025;                 // -12 % .. +12 % in quarter per cents: the gear picker's thresholds lie in between
				Terrain G = SlopedGround(Grade);
				Rig R;
				InitGameTahr(R, G, Cargo);
				R.In.bAutomatic = true;
				R.In.bIgnition = bEngine;
				R.In.bParkingBrake = true;
				const int N = StandingShifts(R, 8.0);
				if (N > Worst) { Worst = N; WorstGrade = Grade; WorstCargo = Cargo; bWorstRun = bEngine; }
			}
	std::printf("    most gear changes in 8 s standing: %d (grade %.2f %%, cargo %.1f t, engine %s)\n", Worst, WorstGrade * 100.0, WorstCargo, bWorstRun ? "running" : "off");
	HTS_CHECK(Worst == 0);
}

HTS_TEST(StandingGear_A_Dead_Engine_Is_Not_Revved_By_A_Shift)
{
	Terrain G = SlopedGround(0.0);
	Rig R;
	InitGameTahr(R, G, 0.0);
	R.In.bAutomatic = true;
	R.In.bIgnition = false;
	R.In.bParkingBrake = true;
	R.Run(3.0);
	R.In.ForceGear = 5; R.Step(); R.In.ForceGear = INT32_MIN;          // the box goes back to the pull-away gear: one real shift
	double Peak = 0.0;
	for (int I = 0; I < 120 * 3; ++I) { R.Step(); Peak = std::max(Peak, R.Veh->Output().EngineRpm); }
	std::printf("    engine off, one shift: peak %.0f rpm, gear %d\n", Peak, R.Veh->Output().Gear);
	HTS_CHECK(Peak < 50.0);
}

// breaking it: pedal taps and a roll down a slope with the engine off must not set the box flipping either
HTS_TEST(StandingGear_Pedal_Taps_And_Rolling_With_The_Engine_Off_Do_Not_Loop)
{
	for (const double Grade : { 0.0, -0.08, 0.08 })
	{
		Terrain G = SlopedGround(Grade);
		Rig R;
		InitGameTahr(R, G, 0.0);
		R.In.bAutomatic = true;
		R.In.bIgnition = false;
		R.In.bParkingBrake = true;
		R.Run(3.0);
		int Last = R.Veh->Output().Gear, Taps = 0, Rolling = 0;
		auto Count = [&](int& N) { const int Gr = R.Veh->Output().Gear; if (Gr != Last) { ++N; Last = Gr; } };
		for (int I = 0; I < 120 * 10; ++I) { R.In.Throttle = (I / 60) % 2 ? 1.0 : 0.0; R.Step(); Count(Taps); }         // the pedal pumped twice a second for 10 s
		R.In.Throttle = 0.0; R.In.bParkingBrake = false;
		for (int I = 0; I < 120 * 15; ++I) { R.Step(); Count(Rolling); }
		std::printf("    grade %3.0f %%: %d changes pumping the pedal 10 s, %d rolling 15 s (%.1f m/s)\n", Grade * 100.0, Taps, Rolling, R.SpeedMs());
		HTS_CHECK(Taps <= 2);
		HTS_CHECK(Rolling <= 6);
	}
}
