// The player's first truck (D-TRUCK1, the head for the producer, 2026-10-27: "to be honest I am not enjoying the driving at all; Unity driving was far better"): a modern Indian-market 6x4 rigid of
// the BS-VI class on the Yak flatbed, not the 1960s KrAZ-250, which stays in the fleet as the Army lorry (heavy_yak). The numbers (claude_temp/out/sources_fleet.md, primary pages):
//   BharatBenz 2832CM (S38): OM 926, "236 KW @2200 rpm", "1250 Nm @ 1200 - 1600 rpm", "G 131, 9F+1R, Mechanical, Synchromesh Gears", "28000 kgs";
//   BharatBenz 2828C (S18): "RAR* 5.375", "Dual Line with ABS", "Maximum Gradeability % 60.3%";
//   ZF 9 S 1310 TO (S40): "9.48–0.75; R 8.97", the on-road overdrive box: the G 131's own ratios are not published, the nine are spaced evenly between them (derived);
//   India's speed governors (CMVR Rule 118): 80 km/h for a goods carrier.
// The head's targets for the feel (2026-10-27): empty 0-60 km/h in about 12-15 s, laden 25-35 s; 20 % laden at 10-15 km/h in first or second; governed at 80 km/h.
#include "HtsTest.h"
#include "Harness.h"

using namespace HtsVeh;

#define HTS_FBAND(Label, Value, Lo, Hi) \
	do { const double V_ = (Value); std::printf("    %-60s %8.2f   band %.2f .. %.2f%s\n", Label, V_, static_cast<double>(Lo), static_cast<double>(Hi), (V_ >= (Lo) && V_ <= (Hi)) ? "" : "   <== OUT"); \
		HTS_CHECK_MSG(V_ >= (Lo) && V_ <= (Hi), std::string(Label) + " = " + HtsTest::Show(V_)); } while (false)

namespace
{
	/** Full throttle on the flat from rest: the time to each speed (s; -1 if not reached in Limit seconds) and the highest speed. */
	struct Run { double T30 = -1.0, T60 = -1.0, Top = 0.0; };
	Run FullThrottle(double CargoT, double Limit)
	{
		Terrain G = FlatGround();
		Rig R;
		InitGameTahr(R, G, CargoT);
		R.In.Brake = 1.0; R.Run(1.0); R.In.Brake = 0.0;
		R.In.Throttle = 1.0;
		Run Out;
		const double T0 = R.Time;
		while (R.Time < T0 + Limit)
		{
			R.Step();
			const double Kmh = R.SpeedKmh();
			if (Out.T30 < 0.0 && Kmh >= 30.0) Out.T30 = R.Time - T0;
			if (Out.T60 < 0.0 && Kmh >= 60.0) Out.T60 = R.Time - T0;
			Out.Top = std::max(Out.Top, Kmh);
		}
		return Out;
	}
}

HTS_TEST(FirstTruck_Acceleration_Empty_And_Laden)
{
	const Run E = FullThrottle(0.0, 40.0), L = FullThrottle(TahrCargoT, 70.0);
	std::printf("    empty %.1f t: 0-30 km/h %.1f s, 0-60 km/h %.1f s; laden %.1f t: 0-30 km/h %.1f s, 0-60 km/h %.1f s (the Army lorry, the KrAZ: about 20 s and 47 s)\n", TahrKerbT, E.T30, E.T60,
		TahrKerbT + TahrCargoT, L.T30, L.T60);
	HTS_FBAND("0-60 km/h empty (s): the head's 12-15", E.T60, 10.0, 15.0);
	HTS_FBAND("0-60 km/h laden 28 t (s): the head's 25-35", L.T60, 25.0, 35.0);
	HTS_FBAND("0-30 km/h empty (s)", E.T30, 2.5, 6.0);
}

HTS_TEST(FirstTruck_Top_Speed_Governed_At_80)
{
	const Run E = FullThrottle(0.0, 90.0);
	std::printf("    empty, flat, full throttle for 90 s: %.1f km/h\n", E.Top);
	HTS_FBAND("top speed (km/h): governed at 80 (CMVR 118)", E.Top, 77.0, 82.0);
}

// 20 % laden: 28 t x g x (0.196 + 0.012) = 57 kN at the wheels, 236 kW at 0.88 x the driveline give about 13 km/h at the rated speed (derived); first or second gear
HTS_TEST(FirstTruck_Climbs_20pct_Laden)
{
	Terrain G = SlopedGround(0.20);
	Rig R;
	InitGameTahr(R, G, TahrCargoT);
	R.In.Brake = 1.0; R.Run(1.5); R.In.Brake = 0.0;
	R.In.Throttle = 1.0;
	R.Run(30.0);
	double Sum = 0.0;
	int N = 0, MaxGear = 0;
	const double T0 = R.Time;
	while (R.Time < T0 + 10.0) { R.Step(); Sum += R.SpeedKmh(); ++N; MaxGear = std::max(MaxGear, R.Veh->Output().Gear); }
	const double Kmh = Sum / std::max(N, 1);
	std::printf("    laden 28 t on 20 %%, full throttle: %.1f km/h over the last 10 s, gear up to %d\n", Kmh, MaxGear);
	HTS_FBAND("20 % laden (km/h): the head's 10-15", Kmh, 10.0, 15.0);
	HTS_CHECK(MaxGear <= 3);
}

// the maker's gradeability (60.3 % for the 2828C at its gross mass) is the steepest start; the map closes made links over 25 % (D-GRD2): the laden truck must pull away on 25 % with room to spare
HTS_TEST(FirstTruck_Pulls_Away_Laden_On_25pct)
{
	Terrain G = SlopedGround(0.25);
	Rig R;
	InitGameTahr(R, G, TahrCargoT);
	R.In.Brake = 1.0; R.Run(1.5); R.In.Brake = 0.0;
	R.In.Throttle = 1.0;
	const V3 P0 = R.B.Origin;
	R.Run(20.0);
	const double Moved = Dot(R.B.Origin - P0, R.B.R.Fwd);
	std::printf("    laden 28 t on 25 %%: %.1f m up the grade in 20 s, %.1f km/h\n", Moved, R.SpeedKmh());
	HTS_CHECK(Moved > 20.0);
}

// ---------------------------------------------------------------- the head's acceleration drive of 2026-10-28 (claude_temp/logs/accel.log): the truck sat in 2nd at the limiter (2390 rpm, 13 km/h) for 30 s.
// The log shows the saved setting started it in Pure real and the two T presses went to Automatic, then Manual: Manual is the driver's keys, it does not shift up by itself. These tests pin
// that down: the automatic never hangs at the limiter, Manual holds the gear the driver chose, and the shift speeds a Manual driver should use for the best acceleration

namespace
{
	/** Full throttle from rest on the flat. Manual: pull away in StartG and shift up when the engine reaches ShiftRpm (ShiftRpm 0: never); Automatic: the box's own map. */
	struct AccelRun { double T30 = -1.0, T60 = -1.0, LimiterS = 0.0; int TopGear = 0; std::vector<double> ShiftKmh, ShiftAtS; };
	AccelRun Accelerate(double CargoT, TransmissionMode Mode, int StartG, double ShiftRpm, double Limit)
	{
		Terrain G = FlatGround();
		Rig R;
		InitGameTahr(R, G, CargoT);
		ApplyTransmission(R.In, Mode);
		R.In.Brake = 1.0;
		if (Mode != TransmissionMode::Automatic) R.In.ForceGear = StartG;
		R.Run(1.0);
		R.In.ForceGear = INT32_MIN; R.In.Brake = 0.0; R.In.Throttle = 1.0;
		AccelRun Out;
		const int NumGears = static_cast<int>(R.S.GearRatios.size());
		const double T0 = R.Time;
		double Since = 1.0;
		while (R.Time < T0 + Limit)
		{
			const VehicleOut& O0 = R.Veh->Output();
			R.In.ShiftRequest = 0;
			if (Mode == TransmissionMode::Manual && ShiftRpm > 0.0 && !O0.bShifting && O0.Gear < NumGears && O0.EngineRpm >= ShiftRpm && Since > 0.5) { R.In.ShiftRequest = 1; Out.ShiftKmh.push_back(R.SpeedKmh()); Out.ShiftAtS.push_back(R.Time - T0); Since = 0.0; }
			R.Step(); Since += R.Dt;
			const VehicleOut& O = R.Veh->Output();
			const double Kmh = R.SpeedKmh();
			if (Out.T30 < 0.0 && Kmh >= 30.0) Out.T30 = R.Time - T0;
			if (Out.T60 < 0.0 && Kmh >= 60.0) Out.T60 = R.Time - T0;
			if (O.EngineRpm > R.S.RedlineRpm - 50.0 && O.Gear < NumGears && !O.bShifting) Out.LimiterS += R.Dt;
			Out.TopGear = std::max(Out.TopGear, O.Gear);
		}
		return Out;
	}
}

HTS_TEST(FirstTruck_Automatic_Never_Hangs_At_The_Limiter)
{
	for (const double Cargo : { 0.0, TahrCargoT })
	{
		const AccelRun A = Accelerate(Cargo, TransmissionMode::Automatic, 0, 0.0, Cargo > 0.0 ? 60.0 : 30.0);
		std::printf("    Automatic, %.1f t: 0-60 km/h %.1f s, up to gear %d, %.2f s at the limiter below top gear\n", TahrKerbT + Cargo, A.T60, A.TopGear, A.LimiterS);
		HTS_CHECK(A.LimiterS < 0.5);
		HTS_CHECK(A.TopGear >= 7);
		HTS_CHECK(A.T60 > 0.0);
	}
}

// Manual without the shift keys holds its gear at the limiter (what the head's drive showed): 2nd tops out at 2400 rpm = 13.4 km/h (1st 9.7)
HTS_TEST(FirstTruck_Manual_Holds_Its_Gear_At_The_Limiter)
{
	const AccelRun M = Accelerate(0.0, TransmissionMode::Manual, 2, 0.0, 20.0);
	std::printf("    Manual in 2nd, no shift keys: up to gear %d, %.1f s at the limiter\n", M.TopGear, M.LimiterS);
	HTS_CHECK(M.TopGear == 2);
	HTS_CHECK(M.LimiterS > 10.0);
}

// the shift speeds of a Manual driver: full throttle, shift up at a set engine speed, from 1st or 2nd. The best point is near the rated speed (2200 rpm: past it the power falls to the governor at
// 2400, and after a shift the engine lands at 2200 x 0.73 = 1600 rpm, the end of the torque plateau). Manual with good shifts is as quick as the automatic (the same 0.35 s automated clutch)
HTS_TEST(FirstTruck_Manual_Shift_Points_And_Acceleration)
{
	for (const double Cargo : { 0.0, TahrCargoT })
	{
		const double Limit = Cargo > 0.0 ? 70.0 : 40.0;
		const AccelRun A = Accelerate(Cargo, TransmissionMode::Automatic, 0, 0.0, Limit);
		double Best60 = 1e9, BestRpm = 0.0;
		int BestStart = 0;
		AccelRun BestRun;
		for (const int StartG : { 1, 2 })
			for (const double Rpm : { 1700.0, 1900.0, 2100.0, 2200.0, 2300.0, 2390.0 })
			{
				const AccelRun M = Accelerate(Cargo, TransmissionMode::Manual, StartG, Rpm, Limit);
				std::printf("    Manual %.1f t, start %d, shift at %4.0f rpm: 0-30 %5.1f s, 0-60 %5.1f s\n", TahrKerbT + Cargo, StartG, Rpm, M.T30, M.T60);
				if (M.T60 > 0.0 && M.T60 < Best60) { Best60 = M.T60; BestRpm = Rpm; BestStart = StartG; BestRun = M; }
			}
		std::string Speeds;
		for (size_t I = 0; I < BestRun.ShiftKmh.size(); ++I) { char B[40]; std::snprintf(B, sizeof(B), " %.0f (%.1f s)", BestRun.ShiftKmh[I], BestRun.ShiftAtS[I]); Speeds += B; }
		std::printf("    best Manual %.1f t: start %d, shift at %.0f rpm, 0-30 %.1f s, 0-60 %.1f s (Automatic %.1f / %.1f s); shifts at km/h (s after the throttle):%s\n", TahrKerbT + Cargo, BestStart, BestRpm,
			BestRun.T30, BestRun.T60, A.T30, A.T60, Speeds.c_str());
		if (Cargo > 0.0) HTS_FBAND("best Manual 0-60 laden 28 t (s): the head's 25-35", Best60, 25.0, 35.0);
		else HTS_FBAND("best Manual 0-60 empty (s): the head's 12-15, ETS2 12-18", Best60, 10.0, 15.0);
		HTS_CHECK(Best60 < A.T60 + 1.0);
	}
}
