// The two-speed transfer box of the KrAZ-250 (AutoKrAZ catalogue, the 2022-04-12 archive of autokraz.com.ua/acat/acat_ru/info/17/216/model.html, read 2026-10-27): high 1.23, low 2.28, behind the
// 5-speed YaMZ-236N (5.26 / 2.90 / 1.52 / 1.00 / 0.66) and in front of the 8.21 final drive. Every gear is multiplied by the range in use; the range changes at a stop or a walking pace (the real box has
// no synchroniser: DriverInput::RangeRequest is taken under TransferRange::ShiftMaxMs and refused above it, VehicleOut::bRangeRefused); the driver's request decides, and the automatic puts low range in by
// itself for a start the high range cannot pull (the producer: key G toggles, the pad sets high / low, the HUD says what happened).
#include "HtsTest.h"
#include "Harness.h"

using namespace HtsVeh;

namespace
{
	/** The game's Yak with the drivetrain of the KrAZ-250 (whatever the harness's defaults are). */
	Spec Kraz250Drivetrain()
	{
		Spec S = MakeGameYakSpec();
		S.GearRatios = { 5.26, 2.90, 1.52, 1.00, 0.66 }; S.ReverseRatio = 5.48; S.FinalDrive = 8.21; S.TransferHigh = 1.23; S.TransferLow = 2.28;
		S.PeakTorqueNm = 883.0; S.Horsepower = 240.0; S.bTurbo = false; S.PeakTorqueRpm = 1250.0; S.RatedRpm = 2100.0; S.RedlineRpm = 2275.0;
		return S;
	}

	void Init(Rig& R, const Terrain& G, double Mass)
	{
		const Spec S = Kraz250Drivetrain();
		R.Init(S, Mass, CogFromFrontShare(S, Mass > 20000.0 ? 0.25 : 0.45, Mass > 20000.0 ? 1.6 : 1.25), G, 0.0, 0.0, 0.0);
	}
}

HTS_TEST(Transfer_Range_Multiplies_Every_Gear)
{
	Terrain G = FlatGround();
	Rig R;
	Init(R, G, 11200.0);
	const Vehicle& V = *R.Veh;
	HTS_CHECK_NEAR(V.Ratio(1), 5.26 * 1.23 * 8.21, 1e-9);
	HTS_CHECK_NEAR(V.Ratio(5), 0.66 * 1.23 * 8.21, 1e-9);
	HTS_CHECK_NEAR(V.Ratio(-1), -5.48 * 1.23 * 8.21, 1e-9);
	R.In.RangeRequest = TransferRange::Low; R.In.bParkingBrake = true; R.Run(2.0);       // Low may be held: asked again it changes nothing
	HTS_CHECK(R.Veh->Output().bLowRange && !R.Veh->Output().bLowRangeAuto && !R.Veh->Output().bRangeRefused);
	HTS_CHECK_NEAR(V.Ratio(1), 5.26 * 2.28 * 8.21, 1e-9);
	// a spec without a transfer box (TransferLow 0) ignores the request (and does not refuse it either: there is nothing to change)
	Spec S = MakeGameYakSpec();
	S.TransferHigh = 1.0; S.TransferLow = 0.0;
	Rig Q;
	Q.Init(S, YakMassKg(), YakCog(S), G, 0.0, 0.0, 0.0);
	const double R1 = Q.Veh->Ratio(1);
	Q.In.RangeRequest = TransferRange::Low; Q.In.bParkingBrake = true; Q.Run(1.0);
	HTS_CHECK(!Q.Veh->Output().bLowRange && !Q.Veh->Output().bRangeRefused);
	HTS_CHECK_NEAR(Q.Veh->Ratio(1), R1, 1e-12);
}

HTS_TEST(Transfer_Request_Taken_Only_At_A_Stop)
{
	Terrain G = FlatGround();
	Rig R;
	Init(R, G, 11200.0);
	R.In.bParkingBrake = true; R.Run(1.0); R.In.bParkingBrake = false;
	R.In.Throttle = 1.0;
	while (R.SpeedMs() < 5.0 && R.Time < 30.0) R.Step();
	// asked for at 18 km/h (one press of G): refused, the HUD gets the refusal for a quarter of a second, nothing changes and nothing is kept for later
	R.In.RangeRequest = TransferRange::Toggle;
	R.Step();
	R.In.RangeRequest = TransferRange::None;
	const bool bRefused = R.Veh->Output().bRangeRefused;
	double RefusedFor = 0.0;
	bool bLowWhileRolling = R.Veh->Output().bLowRange;
	R.In.Throttle = 0.0; R.In.Brake = 0.6;
	while (std::fabs(R.SpeedMs()) > 0.05 && R.Time < 60.0) { R.Step(); bLowWhileRolling |= R.Veh->Output().bLowRange; if (R.Veh->Output().bRangeRefused) RefusedFor += R.Dt; }
	R.Run(2.0);
	std::printf("    G pressed at 18 km/h: refused %d (shown %.2f s), low while rolling %d, low after the stop %d\n", bRefused ? 1 : 0, RefusedFor, bLowWhileRolling ? 1 : 0, R.Veh->Output().bLowRange ? 1 : 0);
	HTS_CHECK(bRefused);
	HTS_CHECK(RefusedFor > 0.15 && RefusedFor < TransferRange::RefusedHoldS + 0.02);
	HTS_CHECK(!bLowWhileRolling);
	HTS_CHECK(!R.Veh->Output().bLowRange);
	// pressed again at the stop: taken
	R.In.RangeRequest = TransferRange::Toggle; R.Step(); R.In.RangeRequest = TransferRange::None;
	R.Run(1.5);
	HTS_CHECK(R.Veh->Output().bLowRange && !R.Veh->Output().bRangeRefused);
	// and the top speed in low range: fifth low at the governed speed, 2275 rpm / (0.66 x 2.28 x 8.21) x 0.546 m
	R.In.Brake = 0.0; R.In.Throttle = 1.0;
	R.Run(80.0);
	const double TopLow = 2275.0 * RpmToRad / (0.66 * 2.28 * 8.21) * R.S.DriveRadius * 3.6;
	std::printf("    low range, full throttle on the flat: %.1f km/h (the gearing allows %.1f)\n", R.SpeedKmh(), TopLow);
	HTS_CHECK(R.Veh->Output().bLowRange);
	HTS_CHECK(R.SpeedKmh() < TopLow + 1.0 && R.SpeedKmh() > 0.8 * TopLow);
}

HTS_TEST(Transfer_Automatic_Puts_Low_Range_In_For_A_Steep_Start)
{
	// laden 24 t on 30 %: first gear high (53.1:1) gives 883 Nm x 53.1 x 0.87 / 0.546 = 75 kN against 71 kN of load: no pull-away; first low (98.5:1) 139 kN
	for (const double Grade : { 0.30, 0.04 })
	{
		Terrain G = SlopedGround(Grade);
		Rig R;
		Init(R, G, 24000.0);
		R.In.Brake = 1.0; R.Run(1.5); R.In.Brake = 0.0;
		R.In.Throttle = 1.0;
		bool bLow = false, bAuto = false;
		const V3 P0 = R.B.Origin;
		for (int I = 0; I < 120 * 20; ++I) { R.Step(); bLow |= R.Veh->Output().bLowRange; bAuto |= R.Veh->Output().bLowRangeAuto; }
		const double Fwd = Dot(R.B.Origin - P0, R.B.R.Fwd);
		std::printf("    laden 24 t on %2.0f %%, the automatic: low range %d (by itself %d), %.1f m in 20 s, %.1f km/h\n", Grade * 100.0, bLow ? 1 : 0, bAuto ? 1 : 0, Fwd, R.SpeedKmh());
		if (Grade > 0.2) { HTS_CHECK(bLow && bAuto); HTS_CHECK(Fwd > 5.0); }
		else HTS_CHECK(!bLow);
	}
	// stopped on the flat after the steep start: the automatic goes back to high range by itself
	Terrain G2;
	G2.Height = [](double X, double) { return X < 30.0 ? 0.30 * X : 9.0; };
	Rig R;
	Init(R, G2, 24000.0);
	R.In.Brake = 1.0; R.Run(1.5); R.In.Brake = 0.0;
	R.In.Throttle = 1.0;
	while (R.B.Origin.X < 45.0 && R.Time < 90.0) R.Step();
	const bool bLowOnTop = R.Veh->Output().bLowRange;
	R.In.Throttle = 0.0; R.In.Brake = 1.0;
	while (std::fabs(R.SpeedMs()) > 0.1 && R.Time < 120.0) R.Step();
	R.In.Brake = 0.0; R.Run(2.0);
	std::printf("    over the top of the ramp in low range %d; stopped on the flat: low range %d\n", bLowOnTop ? 1 : 0, R.Veh->Output().bLowRange ? 1 : 0);
	HTS_CHECK(bLowOnTop);
	HTS_CHECK(!R.Veh->Output().bLowRange);
}

// ---- break attempts: a switch flicked every frame at a standstill (a stuck key, a pad axis read as a button), the range in reverse, a range change asked for in the middle of a gear change
HTS_TEST(Transfer_Break_Switch_Spam_Reverse_And_Mid_Shift)
{
	// every frame: the range changes at most once a second (each change is a shift of the box, 1 s), the truck stays put on the parking brake and nothing goes non-finite
	{
		Terrain G = FlatGround();
		Rig R;
		Init(R, G, 11200.0);
		R.In.bParkingBrake = true;
		int Changes = 0;
		bool bPrev = R.Veh->Output().bLowRange, bFinite = true;
		for (int I = 0; I < 120 * 5; ++I)
		{
			R.In.RangeRequest = (I % 2) == 0 ? TransferRange::Low : TransferRange::High;
			R.Step();
			if (R.Veh->Output().bLowRange != bPrev) { ++Changes; bPrev = R.Veh->Output().bLowRange; }
			bFinite &= std::isfinite(R.B.Com.X) && std::isfinite(R.Veh->Output().EngineRpm);
		}
		std::printf("    the range switch flicked every frame for 5 s at a standstill: %d changes, moved %.3f m\n", Changes, std::fabs(R.B.Origin.X));
		HTS_CHECK(bFinite);
		HTS_CHECK_MSG(Changes <= 6, "at most one change a second: " + HtsTest::Show(Changes));
		HTS_CHECK(std::fabs(R.B.Origin.X) < 0.05);
	}
	// reverse in low range: 5.48 x 2.28 x 8.21 = 102.6:1, a crawl, and slower than reverse in high range
	{
		double Back[2] = {};
		for (const bool bLow : { false, true })
		{
			Terrain G = FlatGround();
			Rig R;
			Init(R, G, 11200.0);
			R.In.RangeRequest = bLow ? TransferRange::Low : TransferRange::High; R.In.bParkingBrake = true; R.Run(2.0); R.In.bParkingBrake = false;
			R.In.bAutomatic = false; R.In.ForceGear = -1; R.In.Throttle = 1.0;
			R.Run(10.0);
			Back[bLow ? 1 : 0] = -R.SpeedKmh();
			HTS_CHECK(R.Veh->Output().bLowRange == bLow);
		}
		const double TopLowReverse = 2275.0 * RpmToRad / (5.48 * 2.28 * 8.21) * 0.546 * 3.6;
		std::printf("    reverse at full throttle after 10 s: %.1f km/h in high range, %.1f km/h in low range (the gearing allows %.1f)\n", Back[0], Back[1], TopLowReverse);
		HTS_CHECK(Back[1] > 1.0 && Back[1] < TopLowReverse + 0.5);
		HTS_CHECK(Back[0] > Back[1] * 1.3);
	}
	// asked for in the middle of a gear change on the move and held until the stop: refused while the truck rolls, it goes in under the walking pace
	{
		Terrain G = FlatGround();
		Rig R;
		Init(R, G, 11200.0);
		R.In.bParkingBrake = true; R.Run(1.0); R.In.bParkingBrake = false;
		R.In.Throttle = 1.0;
		while (!R.Veh->Output().bShifting && R.Time < 30.0) R.Step();
		R.In.RangeRequest = TransferRange::Low;       // held: refused while the truck rolls, taken under the walking pace
		bool bInMoving = false;
		R.In.Throttle = 0.0; R.In.Brake = 0.8;
		while (std::fabs(R.SpeedMs()) > 0.2 && R.Time < 60.0) { R.Step(); bInMoving |= R.Veh->Output().bLowRange && std::fabs(R.SpeedMs()) >= TransferRange::ShiftMaxMs; }
		R.Run(2.0);
		HTS_CHECK(!bInMoving);
		HTS_CHECK(R.Veh->Output().bLowRange);
	}
}

// ---- the driver against the automatic: laden on 30 % the automatic puts low range in for the start; the driver asks for high at the stop: the box goes to high and the automatic keeps out of it
// while the truck stands (no flip back a second later); low asked for again: low, and not "chosen by the automatic"; a toggle (G) from the automatic's low goes to high
HTS_TEST(Transfer_Driver_Request_Against_The_Automatic)
{
	Terrain G = SlopedGround(0.30);
	Rig R;
	Init(R, G, 24000.0);
	R.In.Brake = 1.0; R.Run(2.0);
	HTS_CHECK(R.Veh->Output().bLowRange && R.Veh->Output().bLowRangeAuto);
	R.In.RangeRequest = TransferRange::High; R.Step(); R.In.RangeRequest = TransferRange::None;
	R.Run(4.0);
	std::printf("    laden on 30 %%, the automatic in low: the driver asks for high at the stop: low %d (by the automatic %d) 4 s later\n", R.Veh->Output().bLowRange ? 1 : 0, R.Veh->Output().bLowRangeAuto ? 1 : 0);
	HTS_CHECK(!R.Veh->Output().bLowRange);
	R.In.RangeRequest = TransferRange::Low; R.Step(); R.In.RangeRequest = TransferRange::None;
	R.Run(1.5);
	HTS_CHECK(R.Veh->Output().bLowRange && !R.Veh->Output().bLowRangeAuto);
	// a fresh truck: the automatic's low, then G
	Rig Q;
	Init(Q, G, 24000.0);
	Q.In.Brake = 1.0; Q.Run(2.0);
	HTS_CHECK(Q.Veh->Output().bLowRangeAuto);
	Q.In.RangeRequest = TransferRange::Toggle; Q.Step(); Q.In.RangeRequest = TransferRange::None;
	Q.Run(3.0);
	HTS_CHECK(!Q.Veh->Output().bLowRange);
	// a toggle held down every step (a key read as held) changes the range at most once a second
	int Changes = 0;
	bool bPrev = Q.Veh->Output().bLowRange;
	for (int I = 0; I < 120 * 5; ++I) { Q.In.RangeRequest = TransferRange::Toggle; Q.Step(); if (Q.Veh->Output().bLowRange != bPrev) { ++Changes; bPrev = Q.Veh->Output().bLowRange; } }
	HTS_CHECK_MSG(Changes <= 6, "a held toggle: " + HtsTest::Show(Changes) + " changes in 5 s");
}
