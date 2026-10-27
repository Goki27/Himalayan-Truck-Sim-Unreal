#include "HtsTest.h"

#include "HtsLamps.h"

#include <cmath>
#include <algorithm>
#include <limits>
#include <string>
#include <vector>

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

namespace
{
	// Unreal's lookup of a light profile (Engine/Shaders/Private/IESLightProfilesCommon.ush, ComputeLightProfileMultiplier, called with
	// -LightData.Direction = the light's forward and LightData.Tangent = the light's up), copied so the test can read the texture the way
	// the GPU does: Ray is the direction from the lamp to the lit point, Forward / Up the light's axes.
	double ShaderLookup(const std::vector<float>& Tex, const double* Ray, const double* Forward, const double* Up)
	{
		auto Dot = [](const double* A, const double* B) { return A[0] * B[0] + A[1] * B[1] + A[2] * B[2]; };
		const double ToLight[3] = { -Ray[0], -Ray[1], -Ray[2] };
		double Bi[3] = { Up[1] * Forward[2] - Up[2] * Forward[1], Up[2] * Forward[0] - Up[0] * Forward[2], Up[0] * Forward[1] - Up[1] * Forward[0] };
		const double N = std::sqrt(Dot(Bi, Bi)); for (double& X : Bi) X /= N;
		const double LocalY = Dot(ToLight, Bi), LocalZ = Dot(ToLight, Up);
		const double U = std::asin(Dot(ToLight, Forward)) / Pi + 0.5;
		const double V = std::atan2(-LocalZ, -LocalY) / (2.0 * Pi) + 0.5;
		// bilinear, clamped, texel centres at (i + 0.5) / size
		const int S = ProfileSize;
		auto At = [&](int X, int Y) { X = std::clamp(X, 0, S - 1); Y = std::clamp(Y, 0, S - 1); return static_cast<double>(Tex[static_cast<size_t>(Y) * S + X]); };
		const double Fx = U * S - 0.5, Fy = V * S - 0.5;
		const int X0 = static_cast<int>(std::floor(Fx)), Y0 = static_cast<int>(std::floor(Fy));
		const double Ax = Fx - X0, Ay = Fy - Y0;
		return (At(X0, Y0) * (1 - Ax) + At(X0 + 1, Y0) * Ax) * (1 - Ay) + (At(X0, Y0 + 1) * (1 - Ax) + At(X0 + 1, Y0 + 1) * Ax) * Ay;
	}
	/** A ray ElevDeg up and HeadingDeg right of the nose, in a frame where the nose is +X, right +Y, up +Z (Unreal's). */
	void RayOf(double ElevDeg, double HeadingDeg, double* R)
	{
		const double E = ElevDeg * Pi / 180.0, H = HeadingDeg * Pi / 180.0;
		R[0] = std::cos(E) * std::cos(H); R[1] = std::cos(E) * std::sin(H); R[2] = std::sin(E);
	}
}

HTS_TEST(Lamps_TheDippedBeamIsR112ClassBForLeftHandTraffic)
{
	// R112 6.2.4 class B, written for right-hand traffic and mirrored for India's left-hand traffic (the long reach and the rising cut-off on
	// the kerb side, the left). The lamp sits as in the photometric test: cut-off 0.57 deg down (1 %). Elevation up +, heading right +.
	const BeamShape D = DippedBeam(1.19);
	auto I = [&](double Up, double Right) { return D.Candela * DippedBeamShare(Up, Right, 0.57); };
	HTS_CHECK(I(0.57, 3.43) <= 350.0);                             // B50R: the oncoming driver's eyes
	HTS_CHECK(I(1.0, -2.5) <= 1750.0);                             // BL
	HTS_CHECK(I(-0.57, -1.15) >= 10100.0);                         // 75L
	HTS_CHECK(I(-0.57, 3.43) <= 10600.0);                          // 75R
	HTS_CHECK(I(-0.86, -1.72) >= 10100.0);                         // 50L
	HTS_CHECK(I(-0.86, 3.43) <= 13200.0);                          // 50R
	HTS_CHECK(I(-0.86, 0.0) >= 5100.0);                            // 50V
	HTS_CHECK(I(-1.72, -9.0) >= 1700.0 && I(-1.72, 9.0) >= 1700.0); // 25L, 25R
	for (double Up = -1.72; Up >= -4.0; Up -= 0.1)                  // zone I: under twice 50L
		for (double R = -9.0; R <= 9.0; R += 0.5) HTS_CHECK(I(Up, R) < 2.0 * I(-0.86, -1.72));
	for (double Up = -1.72; Up <= -0.86; Up += 0.1)                 // zone IV: at least 2,500
		for (double R = -5.15; R <= 5.15; R += 0.5) HTS_CHECK(I(Up, R) >= 2500.0);
	double ZoneIII = 0.0;                                           // zone III (above the cut-off toward oncoming traffic and up to 4 U): at most 625
	for (double Up = 0.0; Up <= 4.0; Up += 0.1)
		for (double R = -8.0; R <= 8.0; R += 0.25)
			if (Up >= 1.5 || R >= 0.0) ZoneIII = std::max(ZoneIII, I(Up, R));
	HTS_CHECK_MSG(ZoneIII <= 625.0, "zone III max " + std::to_string(ZoneIII));
	// points 1-8: enough light above the cut-off to read signs (the mirror of the right-hand table)
	HTS_CHECK(I(4.0, -8.0) + I(4.0, 0.0) + I(4.0, 8.0) >= 190.0);
	HTS_CHECK(I(2.0, -4.0) + I(2.0, 0.0) + I(2.0, 4.0) >= 375.0);
	HTS_CHECK(I(0.0, 8.0) >= 65.0 && I(0.0, 4.0) >= 125.0);
	// a clear cut-off: from 0.3 deg below the line to 0.3 above, the light falls by more than ten times
	HTS_CHECK(I(-0.87, 2.0) > 10.0 * I(-0.27, 2.0));
	// the whole beam: R37's H4 dipped filament gives 1,000 lm and a headlamp passes about half to most of it; over 2,000 lm R112 5.9 asks for more
	const double Lm = BeamLumens(false, 1.0);
	HTS_CHECK_MSG(Lm >= 400.0 && Lm <= 2000.0, "dipped beam " + std::to_string(Lm) + " lm");
	// aim: R48 6.2.6.1.2
	const double AimPct = 100.0 * std::tan(D.AimDownDeg * Pi / 180.0);
	HTS_CHECK(AimPct >= 1.5 && AimPct <= 2.0);                      // a lamp over 1.0 m: -1.5 .. -2.0 %
	HTS_CHECK(1.19 / (AimPct / 100.0) >= 50.0 && 1.19 / (AimPct / 100.0) <= 80.0); // where the cut-off meets the road
	for (const double H : { 0.6, 0.87, 0.99 })                      // up to 1.0 m (the Markhor's sit at 0.87 m): -1.0 .. -1.5 %
	{
		const double Pct = 100.0 * std::tan(DippedBeam(H).AimDownDeg * Pi / 180.0);
		HTS_CHECK(Pct >= 1.0 && Pct <= 1.5);
	}
	HTS_CHECK(DippedBeam(std::numeric_limits<double>::quiet_NaN()).AimDownDeg > 0.0); // no height: still dipped
	HTS_CHECK(D.RangeM >= 80.0);
	HTS_CHECK(D.Kelvin > 2500.0 && D.Kelvin < 7000.0);
	HTS_CHECK(DippedBeamShare(std::numeric_limits<double>::quiet_NaN(), 0.0, 1.0) == 0.0);
	HTS_CHECK(DippedBeamShare(-1.0, 150.0, 1.0) < 1e-3);            // nothing backwards
	for (double Up = -30.0; Up <= 30.0; Up += 0.5)
		for (double R = -90.0; R <= 90.0; R += 1.0) HTS_CHECK(DippedBeamShare(Up, R, 1.0) <= 1.0 + 1e-9);
}

HTS_TEST(Lamps_TheMainBeamIsR112ClassB)
{
	const BeamShape M = MainBeam();
	HTS_CHECK(M.Candela >= 40500.0 && M.Candela <= 215000.0);      // 6.3.3, 6.3.3.2
	HTS_CHECK(MainBeamCandela(0.0, 2.5, 1.0) >= 20300.0 && MainBeamCandela(0.0, -2.5, 1.0) >= 20300.0); // H-2.5 L/R
	HTS_CHECK(MainBeamCandela(0.0, 5.0, 1.0) >= 5100.0 && MainBeamCandela(0.0, -5.0, 1.0) >= 5100.0);   // H-5 L/R
	HTS_CHECK(MainBeamCandela(0.0, 0.0, 1.0) >= 0.8 * M.Candela);   // HV inside the 80 % isolux
	HTS_CHECK(2.0 * M.Candela <= 430000.0);                         // R48 6.1.9.1, both lamps
	HTS_CHECK(M.RangeM > DippedBeam(1.19).RangeM && M.AimDownDeg == 0.0);
	HTS_CHECK(MainBeamCandela(-1.5, -1.5, 1.0) >= DippedBeam(1.19).Candela * DippedBeamShare(-1.5, -1.5, 1.0)); // the dipped beam stays on
	for (double Up = -10.0; Up <= 10.0; Up += 0.5)
		for (double R = -40.0; R <= 40.0; R += 1.0) HTS_CHECK(MainBeamCandela(Up, R, 1.0) <= M.Candela * 1.001);
	const double Lm = BeamLumens(true, 1.0);
	HTS_CHECK_MSG(Lm > BeamLumens(false, 1.0) && Lm <= 3000.0, "main beam " + std::to_string(Lm) + " lm");
}

HTS_TEST(Lamps_TheProfileTextureIsTheBeamTheGpuSees)
{
	// the light points straight down with its up axis along the nose (UHtsVehicleLampsComponent): read back through the shader's own lookup,
	// the texture times the returned peak is the beam, in front, to the sides and around the cut-off
	const double Forward[3] = { 0.0, 0.0, -1.0 }, Up[3] = { 1.0, 0.0, 0.0 };
	for (const bool bMain : { false, true })
	{
		std::vector<float> Tex(static_cast<size_t>(ProfileSize) * ProfileSize, -1.0f);
		const double Peak = BeamProfile(bMain, 1.0, Tex.data());
		const double Nominal = bMain ? MainBeam().Candela : DippedBeam(1.19).Candela;
		HTS_CHECK_NEAR(Peak, Nominal, Nominal * 0.02);
		float Lo = 1e9f, Hi = -1e9f;
		for (const float X : Tex) { Lo = std::min(Lo, X); Hi = std::max(Hi, X); }
		HTS_CHECK(Lo >= 0.0f && Hi <= 1.0f + 1e-6f && Hi > 0.95f);
		auto Want = [&](double E, double H) { return bMain ? MainBeamCandela(E, H, 1.0) : DippedBeam(1.19).Candela * DippedBeamShare(E, H, 1.0); };
		for (const double E : { -2.5, -4.0, -8.0, 1.5, 3.0 })
			for (const double H : { -20.0, -6.0, -1.5, 0.0, 3.0, 12.0, 30.0 })
			{
				double R[3]; RayOf(E, H, R);
				const double Got = Peak * ShaderLookup(Tex, R, Forward, Up), W = Want(E, H);
				HTS_CHECK_MSG(std::fabs(Got - W) <= 0.15 * W + 0.01 * Peak, (bMain ? "main" : "dipped") + std::string(" at ") + std::to_string(E) + " up " + std::to_string(H) + " right: " + std::to_string(Got) + " cd, want " + std::to_string(W));
			}
		// behind the lamp: dark
		double R[3]; RayOf(-1.0, 180.0, R);
		HTS_CHECK(ShaderLookup(Tex, R, Forward, Up) < 0.01);
		if (!bMain)
		{
			// the left (kerb) gets more than the right at the same height above the line, and the cut-off survives the texture
			double A[3], B[3]; RayOf(0.0, -8.0, A); RayOf(0.0, 8.0, B);
			HTS_CHECK(ShaderLookup(Tex, A, Forward, Up) > 5.0 * ShaderLookup(Tex, B, Forward, Up));
			double Above[3], Below[3]; RayOf(0.5, 3.0, Above); RayOf(-2.5, 3.0, Below);
			HTS_CHECK(ShaderLookup(Tex, Below, Forward, Up) > 10.0 * ShaderLookup(Tex, Above, Forward, Up));
		}
	}
	HTS_CHECK(BeamProfile(false, 1.0, nullptr) == 0.0);
}

HTS_TEST(Lamps_TheLensGlowsAsSeenFromTheSide)
{
	// a lens is seen from outside its beam (by the cameras and the other drivers), so it glows with the intensity 10 deg to the side, not the
	// beam's peak; the main beam's lens is brighter than the dipped one's
	const double Dip = LensCandela(false, 1.0), Main = LensCandela(true, 1.0);
	HTS_CHECK(Dip > 50.0 && Dip < 1000.0);
	HTS_CHECK(Main > Dip && Main < 5000.0);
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
	for (const SignalLampLight& L : { P, St, F, R }) HTS_CHECK(L.RangeM > 2.0 && L.RangeM <= 4.0); // a glow just behind, never a flood light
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
	for (const char* Id : { "heavy_tahr", "heavy_yak", "heavy_yak_dump", "heavy_yak_tanker", "heavy_yak_cement", "heavy_yak_mixer", "heavy_markhor", "artic_monal" })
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

HTS_TEST(Debug_TheBeamsInNumbers)
{
	if (HtsTest::Setting("lamps").empty()) return;
	std::printf("dipped beam %.0f lm (peak %.0f cd), main beam %.0f lm (peak %.0f cd); lens seen 10 deg aside: dipped %.0f cd, main %.0f cd\n",
		BeamLumens(false, 1.0), DippedBeam(1.19).Candela, BeamLumens(true, 1.0), MainBeam().Candela, LensCandela(false, 1.0), LensCandela(true, 1.0));
	for (const double M : { 10.0, 20.0, 35.0, 50.0, 70.0, 100.0 })
	{
		// the road M metres ahead of a lamp 1.19 m up, in the lamp's own lane (the kerb side): the illuminance on the road surface
		const double E = -std::atan(1.19 / M) * 180.0 / Pi, Dist = std::sqrt(M * M + 1.19 * 1.19);
		const double Lux = DippedBeam(1.19).Candela * DippedBeamShare(E, -1.5, DippedBeam(1.19).AimDownDeg) * (1.19 / Dist) / (Dist * Dist);
		std::printf("  road %3.0f m ahead: %.2f lx from one dipped lamp\n", M, Lux);
	}
}

HTS_TEST(Lamps_TheSpotBeamsLightTheRoadSanely)
{
	// the guard after the white-out of 27 Oct (qa4_hud_night_rain): a dipped lamp lights the road 10 m ahead with about 20-50 lux, never more
	// than 100 lux anywhere on the road, little beyond 50 m; the cone's top edge stays near the horizon
	const SpotBeam M = MainSpot();
	for (const double H : { 1.19, 0.87, 0.6 })                      // the Yak's and the Markhor's lamp heights, and a low one
	{
		const SpotBeam D = DippedSpot(H);
		const double At10 = RoadLux(D, H, 10.0);
		HTS_CHECK_MSG(At10 >= 20.0 && At10 <= 50.0, "road lux at 10 m " + std::to_string(At10));
		double Max = 0.0;
		for (double A = 1.0; A <= 120.0; A += 0.25) Max = std::max(Max, RoadLux(D, H, A));
		HTS_CHECK_MSG(Max <= 100.0, "road lux max " + std::to_string(Max));
		HTS_CHECK(RoadLux(D, H, 50.0) < 1.0);
		HTS_CHECK(D.OuterHalfDeg - D.PitchDownDeg <= 1.5);          // the top edge
		HTS_CHECK_MSG(SpotCandelaAt(D, D.PitchDownDeg) <= 1750.0, "toward the horizon " + std::to_string(SpotCandelaAt(D, D.PitchDownDeg))); // R112 BL
		HTS_CHECK(D.InnerHalfDeg < D.OuterHalfDeg && D.Candela <= 40000.0);
		HTS_CHECK(D.RangeM >= 40.0 && D.RangeM <= 150.0 && M.RangeM > D.RangeM);
	}
	HTS_CHECK(DippedSpot(std::numeric_limits<double>::quiet_NaN()).Candela > 0.0); // no height: a sane beam all the same
	const SpotBeam D = DippedSpot(1.19);
	// main: R112 class B on the horizon
	HTS_CHECK(M.Candela >= 40500.0 && M.Candela <= 215000.0 && M.PitchDownDeg == 0.0);
	HTS_CHECK(SpotCandelaAt(M, 2.5) >= 20300.0 && SpotCandelaAt(M, 5.0) >= 5100.0);
	HTS_CHECK(M.RangeM > D.RangeM);
	// hostile input
	HTS_CHECK(RoadLux(D, std::numeric_limits<double>::quiet_NaN(), 10.0) == 0.0);
	HTS_CHECK(RoadLux(D, 1.2, -5.0) == 0.0 && RoadLux(D, 0.0, 10.0) == 0.0);
	HTS_CHECK(SpotCandelaAt(D, std::numeric_limits<double>::quiet_NaN()) == 0.0);
}

HTS_TEST(Lamps_LensesGlowInASaneRange)
{
	// a lens disc is drawn at most MaxLensNits (a few hundred cd/m2), whatever its lamp
	HTS_CHECK(MaxLensNits <= 1000.0);
	HTS_CHECK(LensNits(DippedSpot(1.19).Candela) <= MaxLensNits && LensNits(MainSpot().Candela) <= MaxLensNits);
	const double Tail = LensNits(SignalLampOf(SignalLampKind::Position).Candela), Stop = LensNits(SignalLampOf(SignalLampKind::Stop).Candela);
	HTS_CHECK(Tail > 10.0 && Stop > 2.0 * Tail);                    // a stop lamp still shows brighter than a tail lamp
	HTS_CHECK(LensNits(-5.0) == 0.0 && LensNits(std::numeric_limits<double>::quiet_NaN()) == 0.0);
}

HTS_TEST(Debug_TheSpotsInNumbers)
{
	if (HtsTest::Setting("lamps").empty()) return;
	for (const double H : { 1.19, 0.87 })
	{
		const SpotBeam D = DippedSpot(H);
		std::printf("lamp %.2f m up: %.0f cd, cone %.2f / %.2f deg, pitched %.2f down; toward the horizon %.0f cd; road lux:", H, D.Candela, D.OuterHalfDeg, D.InnerHalfDeg, D.PitchDownDeg, SpotCandelaAt(D, D.PitchDownDeg));
		for (const double A : { 5.0, 7.5, 10.0, 15.0, 20.0, 30.0, 40.0, 50.0 }) std::printf(" %.0f m %.1f", A, RoadLux(D, H, A));
		std::printf("\n");
	}
}

HTS_TEST(Lamps_TailLampsBarelyLightTheRoad)
{
	// the night picture of 27 Oct (qa5): an 8 m pink pool behind the truck. R7's intensity is along the lamp's axis, toward the driver behind;
	// toward the road below, a real lamp gives a few per cent of it. So the signal lights are level spots with a narrow cone: from a lamp
	// 0.9 m up, the road behind gets at most 0.5 lux from a tail lamp, a few lux from a stop lamp, and nothing past 4 m
	for (const double H : { 0.9, 1.3 })
	{
		double Tail = 0.0, Stop = 0.0;
		for (double A = 0.25; A <= 20.0; A += 0.25)
		{
			Tail = std::max(Tail, RoadLux(SignalSpot(SignalLampKind::Position), H, A));
			Stop = std::max(Stop, RoadLux(SignalSpot(SignalLampKind::Stop), H, A));
			if (A > 4.0) HTS_CHECK(RoadLux(SignalSpot(SignalLampKind::Stop), H, A) == 0.0 && RoadLux(SignalSpot(SignalLampKind::RearIndicator), H, A) == 0.0);
		}
		HTS_CHECK_MSG(Tail <= 0.5, "tail lamp on the road " + std::to_string(Tail) + " lx");
		HTS_CHECK_MSG(Stop <= 3.0 && (H > 1.0 || Stop > Tail), "stop lamp on the road " + std::to_string(Stop) + " lx"); // a lamp up high lights no road within 4 m
	}
	for (const SignalLampKind K : { SignalLampKind::Position, SignalLampKind::Stop, SignalLampKind::FrontIndicator, SignalLampKind::RearIndicator })
	{
		const SpotBeam B = SignalSpot(K);
		HTS_CHECK(B.Candela == SignalLampOf(K).Candela && B.RangeM == SignalLampOf(K).RangeM); // the R7 / R6 intensity on the axis
		HTS_CHECK(B.PitchDownDeg == 0.0 && B.OuterHalfDeg >= 15.0 && B.OuterHalfDeg <= 25.0 && B.InnerHalfDeg < B.OuterHalfDeg); // R7: +-10..15 deg up and down
	}
}

HTS_TEST(Lamps_TheConsoleOverride)
{
	// hts.Lamps.Player: -1 automatic (the default: the rules above, so lit at night and dark by day), 0 always dark, 1 the headlamps and
	// position lamps always on (signals as they are); anything else counts as automatic
	LampInput In; In.Daylight01 = 0.0;
	const LampState Night = [&] { LampState S; In.Dt = 0.1; In.Time = 1.0; StepPlayerLamps(In, S); return S; }();
	In.Daylight01 = 1.0;
	const LampState Day = [&] { LampState S; In.Dt = 0.1; In.Time = 1.0; StepPlayerLamps(In, S); return S; }();
	HTS_CHECK(Night.bDipped && !Day.bDipped);
	HTS_CHECK(LampOverride(Night, -1).bDipped && !LampOverride(Day, -1).bDipped);   // automatic
	LampState Busy = Night; Busy.bStop = true; Busy.bIndicatorLeft = true; Busy.bMain = true;
	const LampState Off = LampOverride(Busy, 0);
	HTS_CHECK(!Off.bDipped && !Off.bMain && !Off.bPosition && !Off.bStop && !Off.bIndicatorLeft && !Off.bIndicatorRight);
	const LampState On = LampOverride(Day, 1);
	HTS_CHECK(On.bDipped && On.bPosition && !On.bMain);
	HTS_CHECK(LampOverride(Busy, 1).bStop && LampOverride(Busy, 1).bIndicatorLeft && LampOverride(Busy, 1).bMain);
	HTS_CHECK(LampOverride(Day, 7).bDipped == Day.bDipped && LampOverride(Night, -5).bDipped == Night.bDipped);
	HTS_CHECK(LampOverride(Busy, -1).bAutoOn == Busy.bAutoOn);      // the memory is untouched
}
