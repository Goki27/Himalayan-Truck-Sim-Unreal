#include "HtsTest.h"

#include "HtsLamps.h"

#include <cmath>
#include <limits>

using namespace Hts;

// The player's lamps against the regulations they come from (HtsLamps.h names the paragraphs).

namespace
{
	LampState Run(LampInput In, LampState S, double Seconds, double Dt = 0.05)
	{
		for (double T = 0.0; T < Seconds - 1e-9; T += Dt) { In.Dt = Dt; In.Time += Dt; StepPlayerLamps(In, S); }
		return S;
	}
	double Dot(const double* A, const double* B) { return A[0] * B[0] + A[1] * B[1] + A[2] * B[2]; }
}

HTS_TEST(Lamps_TheDaylightScaleIsTheSkys)
{
	HTS_CHECK_NEAR(DaylightOfLux(3.0), 0.0, 1e-9);
	HTS_CHECK_NEAR(DaylightOfLux(30000.0), 1.0, 1e-9);
	HTS_CHECK_NEAR(DaylightOfLux(300.0), 0.5, 1e-9);
	HTS_CHECK_NEAR(DaylightOfLux(0.0), 0.0, 1e-9);
	HTS_CHECK_NEAR(DaylightOfLux(1e6), 1.0, 1e-9);
}

HTS_TEST(Lamps_TheAutomaticDippedBeamFollowsR48Annex13)
{
	// R48 Annex 13: under 1,000 lux ON within 2 s; over 7,000 lux OFF after more than 5 s (and at most 300 s); between: the maker's choice (here: stays)
	LampInput In; In.Daylight01 = DaylightOfLux(900.0);
	LampState S = Run(In, LampState(), 0.05);
	HTS_CHECK(S.bDipped);                                          // at once (within the 2 s)
	In.Daylight01 = DaylightOfLux(5000.0);
	S = Run(In, S, 60.0);
	HTS_CHECK(S.bDipped);                                          // between the two: stays on
	In.Daylight01 = DaylightOfLux(8000.0);
	S = Run(In, S, 4.9);
	HTS_CHECK(S.bDipped);                                          // not before 5 s of daylight
	S = Run(In, S, 0.3);
	HTS_CHECK(!S.bDipped);                                         // then off
	In.Daylight01 = DaylightOfLux(5000.0);
	S = Run(In, S, 60.0);
	HTS_CHECK(!S.bDipped);                                         // between the two: stays off
	// a cloud: 3 s of bright light, then dull again, then bright: the 5 s count from the start each time
	In.Daylight01 = DaylightOfLux(500.0); S = Run(In, S, 1.0);
	In.Daylight01 = DaylightOfLux(9000.0); S = Run(In, S, 3.0);
	In.Daylight01 = DaylightOfLux(5000.0); S = Run(In, S, 1.0);
	In.Daylight01 = DaylightOfLux(9000.0); S = Run(In, S, 3.0);
	HTS_CHECK(S.bDipped);
}

HTS_TEST(Lamps_FogAndNightNeedNoSwitch)
{
	LampInput In; In.Daylight01 = 1.0; In.FogVisibilityM = 250.0;
	HTS_CHECK(Run(In, LampState(), 0.1).bDipped);                 // R48 6.2.7.7 lets fog switch them on; under 300 m (as the traffic)
	In.FogVisibilityM = 1e9; In.Daylight01 = std::numeric_limits<double>::quiet_NaN();
	HTS_CHECK(Run(In, LampState(), 0.1).bDipped);                 // no light value: dark is the safe side
	In.Daylight01 = 0.0; In.bIgnition = false;
	HTS_CHECK(!Run(In, LampState(), 1.0).bDipped);                // the automatic beam needs the ignition
}

HTS_TEST(Lamps_TheSwitchAndTheMainBeam)
{
	LampInput In; In.Daylight01 = 1.0;
	HTS_CHECK(!Run(In, LampState(), 1.0).bDipped);                // a bright day, switch on auto: dark
	In.Headlights = 1;
	LampState S = Run(In, LampState(), 0.1);
	HTS_CHECK(S.bDipped && !S.bMain);
	In.Headlights = 2;                                             // K held: the main beam (a flash by day too)
	S = Run(In, S, 0.1);
	HTS_CHECK(S.bMain && S.bDipped);                               // R48 6.2.7.2: the dipped beam may stay on with the main
	In.Headlights = 1; In.bIgnition = false;
	HTS_CHECK(Run(In, S, 0.1).bDipped);                            // the hand switch works without the engine
}

HTS_TEST(Lamps_PositionLampsBurnWithEveryHeadlamp)
{
	// R48 5.12: the headlamps can only be on together with the front and rear position lamps (the tail lamps)
	LampInput In;
	for (const double D : { 0.0, 0.5, 1.0 })
		for (const int H : { 0, 1, 2 })
		{
			In.Daylight01 = D; In.Headlights = H;
			const LampState S = Run(In, LampState(), 0.2);
			HTS_CHECK_EQ(S.bPosition, S.bDipped || S.bMain);
		}
}

HTS_TEST(Lamps_StopLampsFollowTheServiceBrake)
{
	LampInput In; In.bServiceBrake = true;
	HTS_CHECK(Run(In, LampState(), 0.05).bStop);                   // R48 6.7.7.1: with the brake signal, by day too
	In.bServiceBrake = false;
	HTS_CHECK(!Run(In, LampState(), 0.05).bStop);
	In.bServiceBrake = true; In.bIgnition = false;
	HTS_CHECK(!Run(In, LampState(), 0.05).bStop);                  // R48 6.7.7.2: need not burn when the engine cannot run
}

HTS_TEST(Lamps_IndicatorsBlinkAsR48Asks)
{
	// R48 6.5.9: 90 +- 30 flashes a minute; lit within 1 s of the switch, first out within 1.5 s
	LampInput In; In.Time = 12.345; In.Indicator = -1;
	LampState S;
	double FirstOn = -1.0, FirstOff = -1.0; int Rises = 0; bool Was = false;
	for (int i = 0; i < 2000; ++i)                                  // 20 s at 100 Hz
	{
		In.Dt = 0.01; In.Time += 0.01;
		StepPlayerLamps(In, S);
		HTS_CHECK(!S.bIndicatorRight);
		if (S.bIndicatorLeft && FirstOn < 0.0) FirstOn = (i + 1) * 0.01;
		if (!S.bIndicatorLeft && FirstOn >= 0.0 && FirstOff < 0.0) FirstOff = (i + 1) * 0.01;
		if (S.bIndicatorLeft && !Was) ++Rises;
		Was = S.bIndicatorLeft;
	}
	HTS_CHECK(FirstOn >= 0.0 && FirstOn <= 1.0);
	HTS_CHECK(FirstOff > 0.0 && FirstOff <= 1.5);
	const double PerMinute = Rises * 3.0;
	HTS_CHECK_MSG(PerMinute >= 60.0 && PerMinute <= 120.0, "flashes a minute " + std::to_string(PerMinute));
	// hazards: both sides together, also without the ignition (a broken-down truck); the indicator alone needs it
	In.Indicator = 0; In.bHazards = true; In.bIgnition = false;
	S = LampState(); In.Dt = 0.01; In.Time += 0.01; StepPlayerLamps(In, S);
	HTS_CHECK(S.bIndicatorLeft && S.bIndicatorRight);
	In.bHazards = false; In.Indicator = 1; S = LampState(); StepPlayerLamps(In, S);
	HTS_CHECK(!S.bIndicatorRight);
}

HTS_TEST(Lamps_TheBeamsAreR112ClassB)
{
	const BeamShape D = DippedBeam(1.19), M = MainBeam(); // the Yak's lamps are 1.19 m up
	// dipped: 75R (0.57 D, 1.15 R) and 50R (0.86 D, 1.72 R) at least 10,100 cd; 25L / 25R (1.72 D, 9 L/R) at least 1,700 cd; zone I (to 4 D)
	// under twice the 50R value. The beam axis is AimDownDeg below the horizon, so a test point's angle from the axis is about the
	// distance on the screen between the two.
	auto Off = [&](double DownDeg, double SideDeg) { return std::sqrt((DownDeg - D.AimDownDeg) * (DownDeg - D.AimDownDeg) + SideDeg * SideDeg); };
	const double I50R = BeamCandelaAt(D, Off(0.86, 1.72));
	HTS_CHECK(BeamCandelaAt(D, Off(0.57, 1.15)) >= 10100.0);
	HTS_CHECK(I50R >= 10100.0);
	HTS_CHECK(BeamCandelaAt(D, Off(1.72, 9.0)) >= 1700.0);
	HTS_CHECK(D.Candela < 2.0 * I50R);
	// aim: R48 6.2.6.1.2, a lamp more than 1.0 m up: initial aim -1.5 % .. -2.0 %
	const double AimPct = 100.0 * std::tan(D.AimDownDeg * Pi / 180.0);
	HTS_CHECK(AimPct >= 1.5 && AimPct <= 2.0);
	// the dipped beam lights the road to 60 .. 80 m: the cone's axis meets the road there from a lamp 1.0-1.2 m up
	HTS_CHECK(1.1 / std::tan(D.AimDownDeg * Pi / 180.0) >= 50.0 && 1.1 / std::tan(D.AimDownDeg * Pi / 180.0) <= 80.0);
	for (const double H : { 0.6, 0.87, 0.99 })                     // a lamp up to 1.0 m (the Markhor's sit at 0.87 m): -1.0 .. -1.5 %
	{
		const double Pct = 100.0 * std::tan(DippedBeam(H).AimDownDeg * Pi / 180.0);
		HTS_CHECK(Pct >= 1.0 && Pct <= 1.5);
		HTS_CHECK(H / (Pct / 100.0) >= 40.0 && H / (Pct / 100.0) <= 90.0);
	}
	HTS_CHECK(DippedBeam(std::numeric_limits<double>::quiet_NaN()).AimDownDeg > 0.0); // no height: still dipped
	HTS_CHECK(D.RangeM >= 80.0);
	// main: Imax 40,500 .. 215,000 cd (6.3.3, 6.3.3.2), H-2.5 L/R at least 20,300 and H-5 L/R at least 5,100 cd; aimed at the horizon
	HTS_CHECK(M.Candela >= 40500.0 && M.Candela <= 215000.0);
	HTS_CHECK(BeamCandelaAt(M, 2.5) >= 20300.0);
	HTS_CHECK(BeamCandelaAt(M, 5.0) >= 5100.0);
	HTS_CHECK(2.0 * M.Candela <= 430000.0);                        // R48 6.1.9.1, both lamps
	HTS_CHECK(M.AimDownDeg == 0.0);
	HTS_CHECK(M.OuterHalfDeg < D.OuterHalfDeg && M.RangeM > D.RangeM); // longer and narrower
	HTS_CHECK(D.Kelvin > 2500.0 && D.Kelvin < 7000.0 && M.Kelvin == D.Kelvin);
	// the falloff itself: full inside the inner cone, nothing outside the outer, never more than the axis
	HTS_CHECK_NEAR(BeamCandelaAt(D, 0.0), D.Candela, 1e-6);
	HTS_CHECK_NEAR(BeamCandelaAt(D, D.OuterHalfDeg + 0.1), 0.0, 1e-9);
	for (double A = 0.0; A < 30.0; A += 0.5) HTS_CHECK(BeamCandelaAt(D, A) <= D.Candela + 1e-6);
	HTS_CHECK(BeamCandelaAt(D, std::numeric_limits<double>::quiet_NaN()) == 0.0);
}

HTS_TEST(Lamps_SignalLampsAreInTheirBands)
{
	const SignalLampLight P = SignalLampOf(SignalLampKind::Position), St = SignalLampOf(SignalLampKind::Stop);
	const SignalLampLight F = SignalLampOf(SignalLampKind::FrontIndicator), R = SignalLampOf(SignalLampKind::RearIndicator);
	HTS_CHECK(P.Candela >= 4.0 && P.Candela <= 17.0);             // R7 6.1.3.1: rear position R1
	HTS_CHECK(St.Candela >= 60.0 && St.Candela <= 260.0);         // R7 6.1.4.1: stop S1
	HTS_CHECK(F.Candela >= 175.0 && F.Candela <= 1000.0);         // R6 6.1: category 1
	HTS_CHECK(R.Candela >= 50.0 && R.Candela <= 500.0);           // R6 6.1: category 2a
	HTS_CHECK(St.Candela > P.Candela);
	for (const SignalLampLight& L : { P, St, F, R }) HTS_CHECK(L.RangeM > 0.0 && L.RangeM <= 15.0); // a glow, not a lamp that lights the road
}

HTS_TEST(Lamps_HostileInputChangesNothing)
{
	LampInput In; In.Daylight01 = 0.0;
	LampState S = Run(In, LampState(), 0.1);
	const LampState Before = S;
	for (const double Dt : { 0.0, -1.0, std::numeric_limits<double>::quiet_NaN(), std::numeric_limits<double>::infinity() })
	{
		In.Dt = Dt; In.Daylight01 = 1.0;
		StepPlayerLamps(In, S);
		HTS_CHECK_EQ(S.bDipped, Before.bDipped);
	}
	In.Dt = 0.05; In.Time = std::numeric_limits<double>::quiet_NaN(); In.Indicator = 1;
	StepPlayerLamps(In, S);                                         // no clock: the indicator does not blink, nothing breaks
	HTS_CHECK(!S.bIndicatorRight);
	In.Time = 1.0; In.Indicator = 7; In.Headlights = -3;            // a switch value out of range counts as off / auto
	S = LampState(); In.Daylight01 = 1.0; StepPlayerLamps(In, S);
	HTS_CHECK(!S.bIndicatorLeft && !S.bIndicatorRight && !S.bMain && !S.bDipped);
}

HTS_TEST(Lamps_BreakAttempts)
{
	// light that jitters across the switch-off level every frame never gives 5 s of daylight in a row: the beam stays on, no flicker
	LampInput In; In.Daylight01 = 0.0;
	LampState S = Run(In, LampState(), 0.1);
	int Changes = 0; bool Was = S.bDipped;
	for (int i = 0; i < 2000; ++i)
	{
		In.Dt = 0.016; In.Time += 0.016; In.Daylight01 = (i % 2) ? DaylightOfLux(7200.0) : DaylightOfLux(6800.0);
		StepPlayerLamps(In, S);
		if (S.bDipped != Was) ++Changes;
		Was = S.bDipped;
	}
	HTS_CHECK_EQ(Changes, 0);
	HTS_CHECK(S.bDipped);
	// one long hitch of bright light (a 6 s load pause) counts as the time it was: off
	In.Daylight01 = 1.0; In.Dt = 6.0; In.Time += 6.0; StepPlayerLamps(In, S);
	HTS_CHECK(!S.bDipped);
	// infinite daylight is day, not "no value"
	In.Dt = 0.05; In.Daylight01 = std::numeric_limits<double>::infinity();
	HTS_CHECK(!Run(In, LampState(), 6.0).bDipped);
	In.Daylight01 = -std::numeric_limits<double>::infinity();
	HTS_CHECK(Run(In, LampState(), 0.1).bDipped);
	// the clock jumps back (a restarted level keeps the lamp memory): the indicator still blinks, it is not stuck lit
	In.Daylight01 = 1.0; In.Indicator = 1; In.Time = 500.0;
	S = Run(In, LampState(), 1.0);
	In.Time = 3.0;
	int Lit = 0, Dark = 0;
	for (int i = 0; i < 200; ++i) { In.Dt = 0.01; In.Time += 0.01; StepPlayerLamps(In, S); (S.bIndicatorRight ? Lit : Dark)++; }
	HTS_CHECK(Lit > 50 && Dark > 50);
	// left straight to right: the right side starts lit at once, the left goes dark at once
	In.Indicator = -1; S = Run(In, S, 0.2);
	In.Indicator = 1; In.Dt = 0.01; In.Time += 0.01; StepPlayerLamps(In, S);
	HTS_CHECK(S.bIndicatorRight && !S.bIndicatorLeft);
}

HTS_TEST(Lamps_EveryDrivableTruckHasItsLampsWhereTheModelHasThem)
{
	for (const char* Id : { "heavy_yak", "heavy_yak_dump", "heavy_yak_tanker", "heavy_yak_cement", "heavy_yak_mixer", "heavy_markhor", "artic_monal" })
	{
		LampLayout L;
		HTS_CHECK_MSG(PlayerLampLayout(Id, L), Id);
		HTS_CHECK_NEAR(Dot(L.Forward, L.Forward), 1.0, 1e-9);
		// in front of the tail lamps by most of the truck; left and right mirror each other across the middle (within 5 cm)
		HTS_CHECK(Dot(L.HeadL, L.Forward) - Dot(L.TailL, L.Forward) > 400.0);
		HTS_CHECK(Dot(L.HeadR, L.Forward) - Dot(L.TailR, L.Forward) > 400.0);
		const double Side[3] = { -L.Forward[1], L.Forward[0], 0.0 };  // the vehicle's right in the mesh
		HTS_CHECK(Dot(L.HeadR, Side) > Dot(L.HeadL, Side) + 100.0);
		HTS_CHECK(Dot(L.TailR, Side) > Dot(L.TailL, Side) + 100.0);
		HTS_CHECK(std::fabs((Dot(L.HeadR, Side) + Dot(L.HeadL, Side)) - (Dot(L.TailR, Side) + Dot(L.TailL, Side))) < 10.0); // both pairs centred on one line
		HTS_CHECK(std::fabs(L.HeadL[2] - L.HeadR[2]) < 5.0 && std::fabs(L.TailL[2] - L.TailR[2]) < 5.0);
		HTS_CHECK(L.HeadLensCm > 5.0 && L.TailLensCm > 3.0 && L.IndicatorLensCm > 3.0);
		// the indicators sit at their corners
		HTS_CHECK(Dot(L.IndFL, Side) < 0.0 && Dot(L.IndFR, Side) > 0.0 && Dot(L.IndRL, Side) < 0.0 && Dot(L.IndRR, Side) > 0.0);
		HTS_CHECK(Dot(L.IndFL, L.Forward) > Dot(L.IndRL, L.Forward) + 400.0);
	}
	LampLayout None;
	HTS_CHECK(!PlayerLampLayout("traffic_car_hatch_a", None));
	HTS_CHECK(!PlayerLampLayout("", None));
	HTS_CHECK(!PlayerLampLayout(nullptr, None));
}
