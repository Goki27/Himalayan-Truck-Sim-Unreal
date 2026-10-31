#include "HtsTest.h"

#include "HtsLamps.h"

#include <cmath>
#include <functional>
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
	HTS_CHECK_MSG(Lm >= 250.0 && Lm <= 2000.0, "dipped beam " + std::to_string(Lm) + " lm");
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
	// the light's axis AxisDown under the nose, its up axis in the vertical plane (straight down = the point light of 27 Oct; ProfileAxisDownDeg =
	// the spot UHtsVehicleLampsComponent draws since 31 Oct): read back through the shader's own lookup, the texture times the returned peak is
	// the beam, in front, to the sides and around the cut-off
	for (const double AxisDown : { 90.0, ProfileAxisDownDeg })
	for (const bool bMain : { false, true })
	{
		const double P = AxisDown * Pi / 180.0;
		const double Forward[3] = { std::cos(P), 0.0, -std::sin(P) }, Up[3] = { std::sin(P), 0.0, std::cos(P) };
		std::vector<float> Tex(static_cast<size_t>(ProfileSize) * ProfileSize, -1.0f);
		const double Peak = BeamProfile(bMain, 1.0, AxisDown, Tex.data());
		const double Nominal = bMain ? MainBeam().Candela : DippedBeam(1.19).Candela;
		HTS_CHECK_NEAR(Peak, Nominal, Nominal * 0.05);   // the dipped peak is one node of the UMTRI table; the texels sample within 0.2 deg of it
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
	HTS_CHECK(BeamProfile(false, 1.0, 90.0, nullptr) == 0.0);
}

HTS_TEST(Lamps_TheLensGlowsAsSeenFromTheSide)
{
	// a lens is seen from outside its beam (by the cameras and the other drivers), so it glows with the intensity 10 deg to the side, not the
	// beam's peak; the main beam's lens is brighter than the dipped one's
	const double Dip = LensCandela(false, 1.0), Main = LensCandela(true, 1.0);
	HTS_CHECK(Dip > 50.0 && Dip < 1000.0);
	HTS_CHECK(Main > Dip && Main < 5000.0);
}

HTS_TEST(Lamps_TheHeadlampFaceShinesAsIntensityOverArea)
{
	// 30 Oct, the producer: "not even 1 % of real". A lamp face seen along its beam has the luminance I / A (cd/m2); NHTSA's glare sources were
	// 160,000 .. 1,400,000 cd/m2 (DOT HS 809 672). The old disc glowed at 300.
	constexpr double Cut = 1.0, LensCm = 14.0, Unbounded = 1e12;
	const double Area = Pi * 0.07 * 0.07;
	double Peak = 0.0, PeakE = 0.0, PeakH = 0.0;
	for (double E = -4.0; E <= 1.0; E += 0.05)
		for (double H = -10.0; H <= 10.0; H += 0.25)
		{
			const double C = DippedBeam(1.19).Candela * DippedBeamShare(E, H, Cut);
			if (C > Peak) { Peak = C; PeakE = E; PeakH = H; }
		}
	const double Face = HeadlampNits(false, Cut, PeakE, PeakH, LensCm, Unbounded);
	HTS_CHECK_MSG(std::fabs(Face - Peak / Area) <= 0.05 * Peak / Area, "face along the beam " + std::to_string(Face) + " cd/m2, I/A " + std::to_string(Peak / Area));
	HTS_CHECK_MSG(Face >= 160000.0 && Face <= 1.6e6, "face in the glare-source range: " + std::to_string(Face));
	// an oncoming driver sits above the cut-off (R112 zone III, 625 cd at most there): the face is still thousands of times the night's white point
	const double Ahead = HeadlampNits(false, Cut, 0.0, 0.0, LensCm, Unbounded);
	HTS_CHECK_MSG(Ahead >= 3000.0 && Ahead <= 60000.0, "level ahead " + std::to_string(Ahead));
	// the main beam's face is brighter than the dipped one's along the axis
	HTS_CHECK(HeadlampNits(true, Cut, 0.0, 0.0, LensCm, Unbounded) > Face);
	// from the side the lens is still seen (reflector glow) but at a small share; from behind it is dark
	const double Side = HeadlampNits(false, Cut, 0.0, 80.0, LensCm, Unbounded);
	HTS_CHECK_MSG(Side >= 300.0 && Side <= 0.02 * Face, "side " + std::to_string(Side));
	HTS_CHECK(HeadlampNits(false, Cut, 0.0, 180.0, LensCm, Unbounded) == 0.0);
	HTS_CHECK(HeadlampNits(false, Cut, 0.0, -170.0, LensCm, Unbounded) == 0.0);
	// the cap (the float range of the scene colour) and a bigger lens: the same lamp over more area is dimmer
	HTS_CHECK(HeadlampNits(false, Cut, PeakE, PeakH, LensCm, 20000.0) == 20000.0);
	HTS_CHECK(HeadlampNits(false, Cut, PeakE, PeakH, 2.0 * LensCm, Unbounded) < 0.3 * Face);
	// hostile input: nothing glows, nothing is NaN
	const double Nan = std::numeric_limits<double>::quiet_NaN(), Inf = std::numeric_limits<double>::infinity();
	HTS_CHECK(HeadlampNits(false, Cut, Nan, 0.0, LensCm, Unbounded) == 0.0 && HeadlampNits(false, Cut, 0.0, Nan, LensCm, Unbounded) == 0.0);
	HTS_CHECK(HeadlampNits(false, Nan, 0.0, 0.0, LensCm, Unbounded) == 0.0);
	HTS_CHECK(HeadlampNits(false, Cut, 0.0, 0.0, 0.0, Unbounded) == 0.0 && HeadlampNits(false, Cut, 0.0, 0.0, -5.0, Unbounded) == 0.0 && HeadlampNits(false, Cut, 0.0, 0.0, Nan, Unbounded) == 0.0);
	HTS_CHECK(HeadlampNits(false, Cut, 0.0, 0.0, LensCm, 0.0) == 0.0 && HeadlampNits(false, Cut, 0.0, 0.0, LensCm, -1.0) == 0.0 && HeadlampNits(false, Cut, 0.0, 0.0, LensCm, Nan) == 0.0);
	HTS_CHECK(std::isfinite(HeadlampNits(false, Cut, 0.0, 0.0, 1e-6, Inf)) || HeadlampNits(false, Cut, 0.0, 0.0, 1e-6, Inf) == 0.0);
	for (double E = -90.0; E <= 90.0; E += 15.0)
		for (double H = -200.0; H <= 200.0; H += 20.0)
		{
			const double V = HeadlampNits(false, Cut, E, H, LensCm, 50000.0);
			HTS_CHECK(std::isfinite(V) && V >= 0.0 && V <= 50000.0);
		}
}

HTS_TEST(Lamps_TheNearRoadIsNotAsBrightAsTheReach)
{
	// 30 Oct: the old fall-off under the cut-off was a Gaussian that was still half of the peak 6 deg down, so the first 10 m of road clipped
	// to white (22 lux a lamp) with a hard edge. Intensity falls under the line; R112's points (zone IV at least 2,500 cd) still hold.
	// Updated with UMTRI-2003-37 (see Lamps_TheRoadAheadFallsOffAsUmtriMeasuredIt): the windows below are the data-based ones (3 deg under the line still lights the road at 0.3-0.4 of the plateau; 10 m ahead 1.5 .. 6 lx a lamp; beam flux 250 .. 1,200 lm, class E: at least 20 % of the 1,200 lm bulb).
	constexpr double Cut = 1.0;
	const double Peak = DippedBeam(1.19).Candela;
	const auto I = [&](double BelowLine, double H) { return Peak * DippedBeamShare(-Cut - BelowLine, H, Cut); };
	for (const double H : { -3.0, -1.5, 0.0, 3.0 })
	{
		HTS_CHECK_MSG(I(6.0, H) <= 0.4 * Peak, "6 deg under the line, heading " + std::to_string(H) + ": " + std::to_string(I(6.0, H)) + " cd");
		HTS_CHECK_MSG(I(3.0, H) >= 0.25 * I(0.5, H), "3 deg under the line still lights the road ahead, heading " + std::to_string(H));
		HTS_CHECK(I(8.0, H) <= I(6.0, H) && I(6.0, H) <= I(3.0, H) + 1e-9);   // monotone
	}
	// the road 10 m ahead in the lamp's lane (down 6.8 deg from a lamp 1.19 m up, 5.8 deg under the line): one lamp lights it with 8 .. 16 lux
	const double Down = std::atan(1.19 / 10.0) * 180.0 / Pi, Dist = std::sqrt(100.0 + 1.19 * 1.19);
	const double Lux10 = Peak * DippedBeamShare(-Down, -1.5, DippedBeam(1.19).AimDownDeg) * (1.19 / Dist) / (Dist * Dist);
	HTS_CHECK_MSG(Lux10 >= 1.5 && Lux10 <= 6.0, "road 10 m ahead, one lamp: " + std::to_string(Lux10) + " lx");
	// the whole beam stays inside the 24 V truck H4 low beam flux (OSRAM data sheet: 1,200 lm)
	HTS_CHECK_MSG(BeamLumens(false, 1.0) >= 250.0 && BeamLumens(false, 1.0) <= 1200.0, "dipped beam " + std::to_string(BeamLumens(false, 1.0)) + " lm");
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

HTS_TEST(Lamps_LensesGlowInASaneRange)
{
	// a lens disc is drawn at most MaxLensNits (a few hundred cd/m2), whatever its lamp
	HTS_CHECK(MaxLensNits <= 1000.0);
	HTS_CHECK(LensNits(DippedBeam(1.19).Candela) <= MaxLensNits && LensNits(MainBeam().Candela) <= MaxLensNits);
	const double Tail = LensNits(SignalLampOf(SignalLampKind::Position).Candela), Stop = LensNits(SignalLampOf(SignalLampKind::Stop).Candela);
	HTS_CHECK(Tail > 10.0 && Stop > 2.0 * Tail);                    // a stop lamp still shows brighter than a tail lamp
	HTS_CHECK(LensNits(-5.0) == 0.0 && LensNits(std::numeric_limits<double>::quiet_NaN()) == 0.0);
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
	const LampState Main = LampOverride(Day, 2);                     // 30 Oct, the fog A/B: 2 = the main beam held (with the dipped beam and the position lamps), no key needed
	HTS_CHECK(Main.bMain && Main.bDipped && Main.bPosition);
	HTS_CHECK(LampOverride(Day, 7).bDipped == Day.bDipped && LampOverride(Night, -5).bDipped == Night.bDipped && !LampOverride(Day, 7).bMain);
	HTS_CHECK(LampOverride(Day, 7).bDipped == Day.bDipped && LampOverride(Night, -5).bDipped == Night.bDipped);
	HTS_CHECK(LampOverride(Busy, -1).bAutoOn == Busy.bAutoOn);      // the memory is untouched
}

namespace
{
	/** R112 6.2.4 class B dipped beam, mirrored for left-hand traffic (Lamps_TheDippedBeamIsR112ClassBForLeftHandTraffic's list), for any
	 *  intensity function I(up deg, right deg) with the cut-off 0.57 deg down (the photometric test's aim). Returns what fails. */
	std::vector<std::string> R112DippedFails(const std::function<double(double, double)>& I)
	{
		std::vector<std::string> Out;
		auto Need = [&](bool bOk, const std::string& What, double V) { if (!bOk) Out.push_back(What + " " + std::to_string(static_cast<int>(V)) + " cd"); };
		Need(I(0.57, 3.43) <= 350.0, "B50R (glare) over 350:", I(0.57, 3.43));
		Need(I(1.0, -2.5) <= 1750.0, "BL over 1750:", I(1.0, -2.5));
		Need(I(-0.57, -1.15) >= 10100.0, "75L under 10100:", I(-0.57, -1.15));
		Need(I(-0.57, 3.43) <= 10600.0, "75R over 10600:", I(-0.57, 3.43));
		Need(I(-0.86, -1.72) >= 10100.0, "50L under 10100:", I(-0.86, -1.72));
		Need(I(-0.86, 3.43) <= 13200.0, "50R over 13200:", I(-0.86, 3.43));
		Need(I(-0.86, 0.0) >= 5100.0, "50V under 5100:", I(-0.86, 0.0));
		Need(I(-1.72, -9.0) >= 1700.0, "25L under 1700:", I(-1.72, -9.0));
		Need(I(-1.72, 9.0) >= 1700.0, "25R under 1700:", I(-1.72, 9.0));
		double ZoneI = 0.0, ZoneIV = 1e9, ZoneIII = 0.0;
		for (double Up = -1.72; Up >= -4.0; Up -= 0.1) for (double R = -9.0; R <= 9.0; R += 0.5) ZoneI = std::max(ZoneI, I(Up, R));
		for (double Up = -1.72; Up <= -0.86; Up += 0.1) for (double R = -5.15; R <= 5.15; R += 0.5) ZoneIV = std::min(ZoneIV, I(Up, R));
		for (double Up = 0.0; Up <= 4.0; Up += 0.1) for (double R = -8.0; R <= 8.0; R += 0.25) if (Up >= 1.5 || R >= 0.0) ZoneIII = std::max(ZoneIII, I(Up, R));
		Need(ZoneI < 2.0 * I(-0.86, -1.72), "zone I over twice 50L:", ZoneI);
		Need(ZoneIV >= 2500.0, "zone IV under 2500:", ZoneIV);
		Need(ZoneIII <= 625.0, "zone III over 625:", ZoneIII);
		Need(I(4.0, -8.0) + I(4.0, 0.0) + I(4.0, 8.0) >= 190.0, "points 1-3 under 190:", I(4.0, -8.0) + I(4.0, 0.0) + I(4.0, 8.0));
		Need(I(2.0, -4.0) + I(2.0, 0.0) + I(2.0, 4.0) >= 375.0, "points 4-6 under 375:", I(2.0, -4.0) + I(2.0, 0.0) + I(2.0, 4.0));
		Need(I(0.0, 8.0) >= 65.0, "point 7 under 65:", I(0.0, 8.0));
		Need(I(0.0, 4.0) >= 125.0, "point 8 under 125:", I(0.0, 4.0));
		return Out;
	}
	/** India's own table: AIS-010 (Part 1) Rev.1:2010 Table 1, class B, left-hand traffic (the standard is "based on ECE R112 Revision 1 Amendment 4
	 *  ... certain changes were necessary in the Indian context", foreword 0.3-0.4). Lux on the screen at 25 m, times 625 = cd. Its maxima are stricter
	 *  than the later R112 cd table (B50R 0.4 lx = 250 cd, 75R 12 lx = 7,500 cd, 50R 15 lx = 9,375 cd, zone III 0.7 lx = 437.5 cd); its minima are lower
	 *  (R112's stay as the test above). Zone IV 3 lx = 1,875 cd (the one the round spots before 31 Oct missed: 1,000). */
	std::vector<std::string> Ais010Fails(const std::function<double(double, double)>& I)
	{
		std::vector<std::string> Out;
		auto Need = [&](bool bOk, const std::string& What, double V) { if (!bOk) Out.push_back("AIS-010 " + What + " " + std::to_string(static_cast<int>(V)) + " cd"); };
		Need(I(0.57, 3.43) <= 0.4 * 625.0, "B50R over 250:", I(0.57, 3.43));
		Need(I(-0.57, -1.15) >= 12.0 * 625.0, "75L under 7500:", I(-0.57, -1.15));
		Need(I(-0.57, 3.43) <= 12.0 * 625.0, "75R over 7500:", I(-0.57, 3.43));
		Need(I(-0.86, 3.43) <= 15.0 * 625.0, "50R over 9375:", I(-0.86, 3.43));
		Need(I(-0.86, -1.72) >= 12.0 * 625.0, "50L under 7500:", I(-0.86, -1.72));
		Need(I(-0.86, 0.0) >= 6.0 * 625.0, "50V under 3750:", I(-0.86, 0.0));
		Need(I(-1.72, 9.0) >= 2.0 * 625.0 && I(-1.72, -9.0) >= 2.0 * 625.0, "25R / 25L under 1250:", std::min(I(-1.72, 9.0), I(-1.72, -9.0)));
		double ZoneIII = 0.0, ZoneIV = 1e9;
		for (double Up = 0.0; Up <= 4.0; Up += 0.1) for (double R = -8.0; R <= 8.0; R += 0.25) if (Up >= 1.5 || R >= 0.0) ZoneIII = std::max(ZoneIII, I(Up, R));
		for (double Up = -1.72; Up <= -0.86; Up += 0.1) for (double R = -5.15; R <= 5.15; R += 0.5) ZoneIV = std::min(ZoneIV, I(Up, R));
		Need(ZoneIII <= 0.7 * 625.0, "zone III over 437:", ZoneIII);
		Need(ZoneIV >= 3.0 * 625.0, "zone IV under:", ZoneIV);
		return Out;
	}
	std::string Joined(const std::vector<std::string>& V) { std::string S; for (const std::string& X : V) S += X + "; "; return S; }
}

HTS_TEST(Lamps_TheDippedBeamMeetsIndiasAis010TableForLeftHandTraffic)
{
	// the producer, 30 Oct: "we are building for India". The shape (the profile's source) against AIS-010 Part 1 Table 1; the profile as the GPU draws
	// it: Lamps_TheProfiledBeamIsR112AndAis010AsTheGpuDrawsIt
	const auto Shape = [](double Up, double Right) { return DippedBeam(1.19).Candela * DippedBeamShare(Up, Right, 0.57); };
	const std::vector<std::string> F1 = Ais010Fails(Shape);
	HTS_CHECK_MSG(F1.empty(), "shape: " + Joined(F1));
}

namespace
{
	/** UMTRI-2003-37 Table 4, median cd of 20 European halogen low beams (12.8 V), rows 1 D .. 5 D below the axis; the left half is the oncoming side of a right-hand-traffic lamp (our right, +heading in left-hand traffic),
	 *  the right half the kerb side (our left, -heading). Columns: left 45L .. 0 (23 values), right 0.5R .. 45R (22 values). Checked against the PDF (refs/UMTRI-2003-37.SOURCE.txt). */
	struct UmtriRow { double DownDeg; double Left[23]; double Right[22]; };
	const double UmtriLeftDeg[23] = { 45, 40, 35, 30, 25, 20, 15, 10, 9, 8, 7, 6, 5, 4.5, 4, 3.5, 3, 2.5, 2, 1.5, 1, 0.5, 0 };
	const double UmtriRightDeg[22] = { 0.5, 1, 1.5, 2, 2.5, 3, 3.5, 4, 4.5, 5, 6, 7, 8, 9, 10, 15, 20, 25, 30, 35, 40, 45 };
	const UmtriRow UmtriRows[] = {
		{ 1.0, { 18, 23, 34, 66, 140, 222, 343, 858, 1087, 1303, 1548, 1939, 2226, 2435, 2773, 3080, 3317, 3606, 3909, 4303, 4829, 5678, 7744 }, { 10418, 13340, 14238, 14134, 13278, 11974, 10568, 8604, 7041, 6129, 4925, 4177, 3431, 2614, 2046, 805, 374, 184, 78, 40, 12, 6 } },
		{ 1.5, { 19, 23, 42, 87, 243, 463, 1026, 2436, 3093, 3743, 4641, 5189, 6291, 6563, 7364, 8362, 8653, 9187, 9874, 10615, 12409, 12675, 14242 }, { 15185, 16848, 16582, 15552, 14166, 13119, 11891, 10502, 9244, 7760, 6239, 5083, 4285, 3000, 2373, 1172, 496, 179, 86, 44, 12, 7 } },
		{ 2.0, { 20, 28, 45, 105, 341, 714, 1663, 3702, 4294, 5022, 5394, 6228, 7748, 8529, 9397, 10211, 10905, 11736, 12599, 13716, 14302, 14482, 16128 }, { 17250, 16410, 15291, 14418, 13589, 12543, 11683, 11033, 9952, 8830, 7254, 6132, 5300, 4196, 3382, 1812, 580, 269, 102, 52, 12, 7 } },
		{ 3.0, { 25, 32, 48, 134, 437, 1141, 2396, 4131, 5018, 5701, 6075, 6647, 7379, 7808, 8286, 8882, 9378, 9740, 10003, 9994, 10008, 10925, 10709 }, { 10310, 10145, 10099, 10333, 10285, 9780, 9063, 8390, 8038, 7842, 6715, 5876, 5188, 4737, 4466, 2152, 708, 326, 141, 57, 13, 5 } },
		{ 4.0, { 18, 47, 57, 191, 516, 1301, 2373, 3443, 3733, 4165, 4336, 4638, 4926, 5208, 5395, 5568, 5642, 5719, 5891, 6089, 6423, 6369, 6248 }, { 6174, 6288, 6205, 6026, 5862, 5811, 5743, 5585, 5419, 5298, 4756, 4197, 4061, 3805, 3599, 2282, 931, 370, 171, 55, 13, 5 } },
		{ 5.0, { 24, 41, 75, 207, 601, 1384, 2190, 2756, 2941, 3081, 3099, 3425, 3693, 3779, 3801, 3832, 3838, 4037, 4091, 4032, 3917, 3856, 3920 }, { 4014, 3983, 4065, 4210, 4239, 4222, 4200, 4175, 4096, 3977, 3694, 3462, 3133, 2914, 2801, 1794, 944, 356, 148, 63, 12, 5 } },
	};
	/** Mean squared natural-log error of a beam against the UMTRI medians (x TruckScale: the truck's 1,200 lm H4 against the cars' lamps; the model's cut-off line at 0.57 against the data's 0.85 D: the elevation is shifted by 0.28),
	 *  from 30 deg left of the kerb side to 30 deg right, with 100 cd of floor so the dark far field does not dominate. */
	double UmtriError(const std::function<double(double, double)>& I)
	{
		constexpr double TruckScale = 1.16;
		double Sum = 0.0; int N = 0;
		for (const UmtriRow& R : UmtriRows)
		{
			for (int K = 0; K < 23; ++K) if (UmtriLeftDeg[K] <= 30.0) { const double M = I(-(R.DownDeg - 0.28), +UmtriLeftDeg[K]); const double E = std::log((M + 100.0) / (TruckScale * R.Left[K] + 100.0)); Sum += E * E; ++N; }
			for (int K = 0; K < 22; ++K) if (UmtriRightDeg[K] <= 30.0) { const double M = I(-(R.DownDeg - 0.28), -UmtriRightDeg[K]); const double E = std::log((M + 100.0) / (TruckScale * R.Right[K] + 100.0)); Sum += E * E; ++N; }
		}
		return N ? Sum / N : 0.0;
	}
}

HTS_TEST(Lamps_TheRoadAheadFallsOffAsUmtriMeasuredIt)
{
	// 30 Oct (risk #1 of HEADLIGHT_NUMBERS_REGISTER.md closed with data): UMTRI-2003-37 (Schoettle, Sivak, Flannagan, Kosmatka: a market-weighted description of low-beam headlighting patterns in Europe, 2003; 20 lamps, sales-weighted,
	// median of Table 4, 12.8 V, left lamp). Median candela at the middle of the beam (0.5R column of the right half) and at 0 (left half), degrees below the horizontal axis, aimed 0.6 deg down:
	// the peak is at 2 D and the light falls by about a factor e every 2.2 deg beyond it. Our model's fall-off, relative to its plateau under the cut-off line, must follow that (the cut-off line sits at 0.85 D in this data, where the rise is half done).
	struct Row { double Down, Cd05R, Cd0; };
	static const Row Umtri[] = { { 2.0, 17250, 16128 }, { 2.5, 14114, 14123 }, { 3.0, 10310, 10709 }, { 3.5, 8288, 8515 }, { 4.0, 6174, 6248 }, { 4.5, 5001, 5133 }, { 5.0, 4014, 3920 } };
	constexpr double Cut = 1.0, LineD = 0.85;
	const double Peak = DippedBeam(1.19).Candela;
	// Down = degrees below the lamp axis in the data, Below = Down - 0.85; the model read at the data's own two columns (0.5R = our 0.5 deg to the kerb, and 0), mirrored for left-hand traffic
	const auto Share = [&](double Down, double Heading) { return DippedBeamShare(-Cut - (Down - LineD), Heading, Cut); };
	for (const Row& R : Umtri)
	{
		const double Real = 0.5 * (R.Cd05R / 17250.0 + R.Cd0 / 16128.0);
		const double Model = 0.5 * (Share(R.Down, -0.5) / Share(2.0, -0.5) + Share(R.Down, 0.0) / Share(2.0, 0.0));
		HTS_CHECK_MSG(std::fabs(Model - Real) <= 0.06 * Real + 0.02, std::to_string(R.Down) + " deg down: model " + std::to_string(Model) + " of the peak, UMTRI median " + std::to_string(Real));
	}
	// beyond the table (the report prints 5 D at most): the same fall-off carries on, never up
	HTS_CHECK(Share(8.0, 2.0) < Share(5.0, 2.0) && Share(12.0, 2.0) < Share(8.0, 2.0) && Share(12.0, 2.0) > 0.0);
	// the road 10 m ahead in the lamp's lane, one lamp: about what the median lamp gave at 3.8 deg (4.7 lx for a 0.66 m lamp), less for a truck lamp that sees the road 6.8 deg down
	const double Down10 = std::atan(1.19 / 10.0) * 180.0 / Pi, Dist = std::sqrt(100.0 + 1.19 * 1.19);
	const double Lux10 = Peak * DippedBeamShare(-Down10, -1.5, DippedBeam(1.19).AimDownDeg) * (1.19 / Dist) / (Dist * Dist);
	HTS_CHECK_MSG(Lux10 >= 1.5 && Lux10 <= 6.0, "road 10 m ahead, one lamp: " + std::to_string(Lux10) + " lx");
}

HTS_TEST(Lamps_BreakTheNearRoadFallOff)
{
	// break attempts: the table plus tail must be continuous, never reach 0 or jump, for every aim and heading, and a hostile elevation changes
	// nothing. Under the line a real lamp rises to its hot spot 2 D and at wide angles down to 4 D (UMTRI-2003-37, 31 Oct: the shape is that
	// table), so it may rise inside the measured rows; past them (the extrapolated tail) it only falls
	for (const double Cut : { 0.5, 1.0, 1.75, 3.0 })
		for (const double H : { -20.0, -3.0, 0.0, 3.0, 40.0 })
		{
			// from the end of the cut-off's 0.35 deg rise; the data itself climbs up to 16 % per 0.05 deg between 1 D and 1.5 D on the oncoming side
			double Prev = DippedBeamShare(-Cut - 0.35, H, Cut);
			for (double Below = 0.4; Below <= 25.0; Below += 0.05)
			{
				const double S = DippedBeamShare(-Cut - Below, H, Cut);
				HTS_CHECK(S > 0.0);                                            // never dark under the line
				HTS_CHECK_MSG(std::fabs(S - Prev) <= 0.2 * std::max(S, Prev) + 1e-9, "a step at " + std::to_string(Below) + " deg under the line, heading " + std::to_string(H)); // no jump: at most 20 % per 0.05 deg
				if (Below - 0.85 > 5.0) HTS_CHECK(S <= Prev + 1e-12);         // the tail past the data only falls
				Prev = S;
			}
		}
	const double NaN = std::numeric_limits<double>::quiet_NaN(), Inf = std::numeric_limits<double>::infinity();
	for (const double E : { NaN, Inf, -Inf, 1e300, -1e300 })
		HTS_CHECK(DippedBeamShare(E, 0.0, 1.0) == 0.0 || (std::isfinite(DippedBeamShare(E, 0.0, 1.0)) && DippedBeamShare(E, 0.0, 1.0) >= 0.0));
}

namespace
{
	/** A headlamp as the GPU draws it since 31 Oct: BeamProfile's texture on a spot ProfileAxisDownDeg under the nose (its up axis in the vertical
	 *  plane), read back through the shader's own lookup and clipped to the spot's outer cone (Unreal draws nothing past it). */
	struct GpuBeam
	{
		std::vector<float> Tex;
		double Peak = 0.0, Forward[3] = {}, Up[3] = {};
		GpuBeam(bool bMain, double CutoffDownDeg) : Tex(static_cast<size_t>(ProfileSize) * ProfileSize)
		{
			const double P = ProfileAxisDownDeg * Pi / 180.0;
			Forward[0] = std::cos(P); Forward[2] = -std::sin(P); Up[0] = std::sin(P); Up[2] = std::cos(P);
			Peak = BeamProfile(bMain, CutoffDownDeg, ProfileAxisDownDeg, Tex.data());
		}
		double operator()(double ElevDeg, double HeadingDeg) const
		{
			double R[3]; RayOf(ElevDeg, HeadingDeg, R);
			if (Dot(R, Forward) < std::cos(ProfileConeHalfDeg * Pi / 180.0)) return 0.0;
			return Peak * ShaderLookup(Tex, R, Forward, Up);
		}
	};
}

HTS_TEST(Lamps_TheProfiledBeamIsR112AndAis010AsTheGpuDrawsIt)
{
	// 31 Oct, the head: "the beam pattern from ECE R112 / AIS-010 for left-hand traffic". The round spots could not draw zone IV or the sign light
	// above the cut-off; a profile can. Every R112 class B point and India's AIS-010 Table 1, read from the texture the way the GPU reads it, the
	// lamp aimed as in the photometric test (cut-off 0.57 deg down).
	const GpuBeam G(false, 0.57);
	const auto I = [&](double Up, double Right) { return G(Up, Right); };
	const std::vector<std::string> R112 = R112DippedFails(I), Ais = Ais010Fails(I);
	HTS_CHECK_MSG(R112.empty(), "R112: " + Joined(R112));
	HTS_CHECK_MSG(Ais.empty(), Joined(Ais));
	// a cut-off line, not a fade: from 0.3 deg under the line to 0.3 deg over it the light falls more than ten times (the shape's own test), on
	// the oncoming side where the line is level
	for (const double H : { 1.0, 2.0, 4.0, 6.0 })
		HTS_CHECK_MSG(I(-0.87, H) > 10.0 * I(-0.27, H), "cut-off at " + std::to_string(H) + " deg right: " + std::to_string(I(-0.87, H)) + " cd under, " + std::to_string(I(-0.27, H)) + " over");
	// the median European low beam (UMTRI-2003-37): the shape is its table (31 Oct), the texture keeps it within a factor 1.1 (the round spots
	// were 0.57 = a factor 1.8, the shape with a Gaussian spread before the table 0.62)
	const double Shape = std::sqrt(UmtriError([](double U, double R) { return DippedBeam(1.19).Candela * DippedBeamShare(U, R, 0.57); }));
	const double Gpu = std::sqrt(UmtriError(I));
	HTS_CHECK_MSG(Shape <= 0.02 && Gpu <= 0.1, "rms ln error against UMTRI: drawn " + std::to_string(Gpu) + ", shape " + std::to_string(Shape));
	// the main beam as drawn: R112 6.3.3 class B
	const GpuBeam M(true, 0.57);
	HTS_CHECK_MSG(M(0.0, 0.0) >= 0.8 * MainBeam().Candela, "main HV " + std::to_string(M(0.0, 0.0)));
	HTS_CHECK(M(0.0, 2.5) >= 20300.0 && M(0.0, -2.5) >= 20300.0 && M(0.0, 5.0) >= 5100.0 && M(0.0, -5.0) >= 5100.0);
}

HTS_TEST(Lamps_TheProfiledBeamLightsTheRoadSanely)
{
	// the road guards the round spots were held to (27-30 Oct), now on the beam as drawn, one lamp at the truck's own aim (1.19 m up, -1.75 %):
	// the white-out guard of 27 Oct (at most 100 lux on the road from 5 m on: under the bumper is not seen from the cab), the road 10 m ahead in
	// UMTRI-2003-37's window (1.8 .. 4.5 lx a lamp; the median lamp gives 2.6 at that angle), the verges 5 m aside at 15 m and the lane 50 m ahead lit
	constexpr double H = 1.19;
	const GpuBeam G(false, DippedBeam(H).AimDownDeg);
	const auto Lux = [&](double Ahead, double Side) {
		const double Flat = std::hypot(Ahead, Side), Dist = std::hypot(Flat, H);
		return G(-std::atan2(H, Flat) * 180.0 / Pi, std::atan2(Side, Ahead) * 180.0 / Pi) * (H / Dist) / (Dist * Dist); };
	double Max = 0.0;
	for (double A = 5.0; A <= 120.0; A += 0.5) for (double Side = -8.0; Side <= 8.0; Side += 1.0) Max = std::max(Max, Lux(A, Side));
	HTS_CHECK_MSG(Max <= 100.0, "road lux max " + std::to_string(Max));
	HTS_CHECK_MSG(Lux(10.0, 0.0) >= 1.8 && Lux(10.0, 0.0) <= 4.5, "10 m ahead " + std::to_string(Lux(10.0, 0.0)) + " lux");
	// (the spots' guard was 0.5, a design value; the median lamp gives 0.46 on the kerb side, 0.57 on the oncoming side)
	HTS_CHECK_MSG(Lux(15.0, -5.0) >= 0.4 && Lux(15.0, 5.0) >= 0.4, "the verges 5 m aside at 15 m " + std::to_string(Lux(15.0, -5.0)) + " / " + std::to_string(Lux(15.0, 5.0)));
	HTS_CHECK_MSG(Lux(50.0, -1.0) >= 0.15, "the lane 50 m ahead " + std::to_string(Lux(50.0, -1.0)) + " lux");
	// the spread: the verges 20 deg to each side of the near road get light; near the line (the far reach) the kerb side (left) is brighter
	const GpuBeam P(false, 0.57);
	HTS_CHECK_MSG(P(-3.0, -20.0) >= 500.0 && P(-3.0, 20.0) >= 500.0, "20 deg aside " + std::to_string(P(-3.0, -20.0)) + " / " + std::to_string(P(-3.0, 20.0)) + " cd");
	HTS_CHECK(P(-0.8, -10.0) > 1.5 * P(-0.8, 10.0));
}

HTS_TEST(Lamps_TheCutOffMeetsTheRoadWhereR48AimsIt)
{
	// 31 Oct, the head: "the low-beam cut-off on the road at the right distance". R48 6.2.6.1.2 aims a lamp over 1.0 m at -1.5 .. -2.0 % and one up to
	// 1.0 m at -1.0 .. -1.5 %: the line meets a level road at height / aim (the Tahr's 1.19 m at -1.75 %: 68 m). In a lane on the oncoming side,
	// where the line is level, the drawn beam lights the road fully well short of that, is half gone shortly before it, and the road a quarter
	// further on is dark.
	for (const double Height : { 1.19, 0.87 })
	{
		const BeamShape D = DippedBeam(Height);
		const GpuBeam G(false, D.AimDownDeg);
		const double LineM = Height / std::tan(D.AimDownDeg * Pi / 180.0);
		constexpr double SideM = 1.5;
		const auto Cd = [&](double AheadM) { return G(-std::atan2(Height, std::hypot(AheadM, SideM)) * 180.0 / Pi, std::atan2(SideM, AheadM) * 180.0 / Pi); };
		const double Full = Cd(0.6 * LineM);
		double Half = 0.0;
		for (double X = 0.6 * LineM; X <= 2.0 * LineM && Half == 0.0; X += 0.25) if (Cd(X) < 0.5 * Full) Half = X;
		const std::string At = std::to_string(Height) + " m lamp, line at " + std::to_string(LineM) + " m: ";
		HTS_CHECK_MSG(Half >= 0.8 * LineM && Half <= LineM, At + "half the light gone at " + std::to_string(Half) + " m");
		HTS_CHECK_MSG(Cd(1.25 * LineM) <= 0.1 * Full, At + std::to_string(Cd(1.25 * LineM)) + " cd a quarter past the line, " + std::to_string(Full) + " short of it");
		HTS_CHECK_MSG(LineM >= 50.0 && LineM <= 80.0, At + "out of R48's aim");
	}
}

HTS_TEST(Lamps_TheProfiledSpotsConeHoldsTheWholeBeam)
{
	// Unreal draws nothing past a spot's outer cone: every direction the beam lights lies inside ProfileConeHalfDeg of the spot's axis (the sign
	// light up to 4 deg over the horizon, the verges 30 deg aside, the road just ahead), and the light the GPU draws is the beam's own flux
	const double P = ProfileAxisDownDeg * Pi / 180.0, Axis[3] = { std::cos(P), 0.0, -std::sin(P) };
	HTS_CHECK(ProfileConeHalfDeg > 0.0 && ProfileConeHalfDeg <= 80.0);   // USpotLightComponent's widest cone
	for (const bool bMain : { false, true })
	{
		double Lost = 0.0;
		for (double E = -89.5; E <= 89.5; E += 0.5)
			for (double H = -179.5; H <= 179.5; H += 0.5)
			{
				double R[3]; RayOf(E, H, R);
				if (Dot(R, Axis) < std::cos((ProfileConeHalfDeg - 1.0) * Pi / 180.0))
					Lost = std::max(Lost, bMain ? MainBeamCandela(E, H, 1.0) : DippedBeam(1.19).Candela * DippedBeamShare(E, H, 1.0));
			}
		HTS_CHECK_MSG(Lost <= 1.0, (bMain ? "main" : "dipped") + std::string(" beam outside the cone: ") + std::to_string(Lost) + " cd");
		const GpuBeam G(bMain, 1.0);
		double Lm = 0.0;
		for (double E = -60.0; E <= 30.0; E += 0.1)
		{
			const double W = std::cos(E * Pi / 180.0) * (0.1 * Pi / 180.0) * (0.25 * Pi / 180.0);
			for (double H = -90.0; H < 90.0; H += 0.25) Lm += G(E, H) * W;
		}
		const double Want = BeamLumens(bMain, 1.0);
		HTS_CHECK_MSG(std::fabs(Lm - Want) <= 0.05 * Want, (bMain ? "main" : "dipped") + std::string(" beam drawn ") + std::to_string(Lm) + " lm, the shape " + std::to_string(Want) + " lm");
	}
}

/** The shape against the UMTRI median, cell by cell (model / (1.16 x median), the error UmtriError squares). --filter Debug_TheShapeAgainstUmtri --set grid=1 */
HTS_TEST(Debug_TheShapeAgainstUmtri)
{
	if (HtsTest::Setting("grid").empty()) return;
	const auto Shape = [](double U, double R) { return DippedBeam(1.19).Candela * DippedBeamShare(U, R, 0.57); };
	std::printf("rms %.3f; rows: down deg; columns: heading (- kerb, + oncoming); cells: model / (1.16 x UMTRI)\n        ", std::sqrt(UmtriError(Shape)));
	const double Cols[] = { -30, -25, -20, -15, -10, -8, -6, -5, -4, -3, -2, -1, 0, 1, 2, 3, 4, 5, 6, 8, 10, 15, 20, 25, 30 };
	for (const double C : Cols) std::printf("%6.0f", C);
	std::printf("\n");
	for (const UmtriRow& R : UmtriRows)
	{
		std::printf("  %4.1f D", R.DownDeg);
		for (const double C : Cols)
		{
			double Real = -1.0;   // the data: heading + (oncoming) = the data's Left columns, - (kerb) = its Right columns
			for (int K = 0; K < 23; ++K) if (C >= 0.0 && UmtriLeftDeg[K] == C) Real = R.Left[K];
			for (int K = 0; K < 22; ++K) if (C < 0.0 && UmtriRightDeg[K] == -C) Real = R.Right[K];
			if (Real < 0.0) { std::printf("     -"); continue; }
			std::printf("%6.2f", Shape(-(R.DownDeg - 0.28), C) / (1.16 * Real));
		}
		std::printf("\n");
	}
}

HTS_TEST(Lamps_BreakTheProfile)
{
	// hostile axes and aims: never a number that is not finite, never outside 0 .. 1; an axis that is not a number or not between 0 and 180 deg
	// gives a dark lamp (peak 0), which shows on screen instead of a beam that points somewhere unknown
	const double NaN = std::numeric_limits<double>::quiet_NaN(), Inf = std::numeric_limits<double>::infinity();
	std::vector<float> Tex(static_cast<size_t>(ProfileSize) * ProfileSize);
	const auto Sane = [&]() { for (const float X : Tex) if (!(X >= 0.0f && X <= 1.0f)) return false; return true; };
	for (const double Axis : { NaN, Inf, -Inf, -10.0, 181.0, 1e300 })
	{
		std::fill(Tex.begin(), Tex.end(), -1.0f);
		HTS_CHECK_MSG(BeamProfile(false, 1.0, Axis, Tex.data()) == 0.0 && Sane() && *std::max_element(Tex.begin(), Tex.end()) == 0.0f, "axis " + std::to_string(Axis));
	}
	for (const double Cut : { NaN, Inf, -Inf, -5.0, 45.0, 1e300 })
		for (const bool bMain : { false, true })
		{
			std::fill(Tex.begin(), Tex.end(), -1.0f);
			const double Peak = BeamProfile(bMain, Cut, ProfileAxisDownDeg, Tex.data());
			HTS_CHECK_MSG(std::isfinite(Peak) && Peak >= 0.0 && Sane(), "cut-off " + std::to_string(Cut));
		}
	for (const double Axis : { 0.0, 30.0, ProfileAxisDownDeg, 90.0, 180.0 })   // every legal axis: a sane texture with its peak at 1
	{
		std::fill(Tex.begin(), Tex.end(), -1.0f);
		const double Peak = BeamProfile(false, 1.0, Axis, Tex.data());
		HTS_CHECK_MSG(Peak > 0.0 && Sane() && *std::max_element(Tex.begin(), Tex.end()) == 1.0f, "axis " + std::to_string(Axis));
	}
	HTS_CHECK(BeamProfile(true, 1.0, ProfileAxisDownDeg, nullptr) == 0.0);
}
