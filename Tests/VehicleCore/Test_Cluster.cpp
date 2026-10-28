// The instrument cluster of the drive HUD (Vehicle/Core/HtsVehCluster.h): needle angles with their limits, the tick marks, the speedometer and tachometer scales, the tachometer bands (idle, peak
// torque, power, redline) of the loaded vehicle, the gear text, mph, a critically damped needle, the layout at every screen size, the fade of the key help and the night brightness.
// Producer 2026-10-27: "currently the screen doesn't show anything, the current speedometer is very bad". Pure C++, no Unreal.
#include "HtsTest.h"
#include "Vehicle/Core/HtsVehCluster.h"

#include <algorithm>

using namespace HtsVeh::Cluster;

namespace
{
	const double Nan = std::nan("");
	const double Inf = HUGE_VAL;

	bool Inside(const Rect& R, double W, double H) { return R.X >= -1e-9 && R.Y >= -1e-9 && R.X + R.W <= W + 1e-9 && R.Y + R.H <= H + 1e-9 && R.W > 0 && R.H > 0; }
	bool Overlap(const Rect& A, const Rect& B) { return A.X < B.X + B.W - 1e-9 && B.X < A.X + A.W - 1e-9 && A.Y < B.Y + B.H - 1e-9 && B.Y < A.Y + A.H - 1e-9; }
	Rect Bounds(const Circle& C) { return Rect{ C.Cx - C.R, C.Cy - C.R, 2 * C.R, 2 * C.R }; }
}

// ---- needle ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------

HTS_TEST(Cluster_Needle_Angle_Spans_240_Degrees_And_Is_Clamped)
{
	HTS_CHECK_NEAR(NeedleAngle(0.0, 0.0, 120.0), -120.0, 1e-9);
	HTS_CHECK_NEAR(NeedleAngle(60.0, 0.0, 120.0), 0.0, 1e-9);                       // the middle of the scale points straight up
	HTS_CHECK_NEAR(NeedleAngle(120.0, 0.0, 120.0), 120.0, 1e-9);
	HTS_CHECK_NEAR(NeedleAngle(30.0, 0.0, 120.0), -60.0, 1e-9);
	// beyond the ends the needle rests on the stop, it does not wrap round
	HTS_CHECK_NEAR(NeedleAngle(-50.0, 0.0, 120.0), -120.0, 1e-9);
	HTS_CHECK_NEAR(NeedleAngle(500.0, 0.0, 120.0), 120.0, 1e-9);
	HTS_CHECK_NEAR(NeedleAngle(1e300, 0.0, 120.0), 120.0, 1e-9);
	// bad numbers: the needle goes home, never NaN
	HTS_CHECK_NEAR(NeedleAngle(Nan, 0.0, 120.0), -120.0, 1e-9);
	HTS_CHECK_NEAR(NeedleAngle(Inf, 0.0, 120.0), 120.0, 1e-9);
	HTS_CHECK_NEAR(NeedleAngle(-Inf, 0.0, 120.0), -120.0, 1e-9);
	HTS_CHECK_NEAR(NeedleAngle(5.0, 10.0, 10.0), -120.0, 1e-9);                     // an empty scale has no direction
	HTS_CHECK_NEAR(NeedleAngle(5.0, 10.0, 0.0), -120.0, 1e-9);
	HTS_CHECK_NEAR(NeedleAngle(5.0, Nan, 10.0), -120.0, 1e-9);
	// monotone over the whole range
	double Prev = -1e9;
	for (int I = -10; I <= 140; ++I) { const double A = NeedleAngle(I, 0.0, 120.0); HTS_CHECK(A >= Prev); Prev = A; }
}

HTS_TEST(Cluster_Point_On_Circle_Zero_Is_Up_And_Angles_Run_Clockwise_On_The_Screen)
{
	const P2 Up = OnCircle(100, 200, 50, 0.0);
	HTS_CHECK_NEAR(Up.X, 100.0, 1e-9); HTS_CHECK_NEAR(Up.Y, 150.0, 1e-9);            // screen y runs down: up is smaller y
	const P2 Right = OnCircle(100, 200, 50, 90.0);
	HTS_CHECK_NEAR(Right.X, 150.0, 1e-9); HTS_CHECK_NEAR(Right.Y, 200.0, 1e-9);
	const P2 Start = OnCircle(0, 0, 10, -120.0);                                       // the scale starts at the lower left
	HTS_CHECK(Start.X < 0.0 && Start.Y > 0.0);
	const P2 End = OnCircle(0, 0, 10, 120.0);                                          // and ends at the lower right
	HTS_CHECK(End.X > 0.0 && End.Y > 0.0);
	HTS_CHECK_NEAR(Start.X, -End.X, 1e-9);
}

HTS_TEST(Cluster_Needle_Filter_Is_Critically_Damped_Frame_Rate_Independent_And_Never_Overshoots)
{
	NeedleFilter F(18.0);
	F.Reset(0.0);
	double Prev = 0.0;
	for (int I = 0; I < 300; ++I)
	{
		const double V = F.Update(60.0, 0.01);
		HTS_CHECK(V >= Prev - 1e-12 && V <= 60.0 + 1e-9);                           // rises smoothly, never past the target
		Prev = V;
	}
	HTS_CHECK_NEAR(Prev, 60.0, 0.01);
	auto Run = [](double Dt) { NeedleFilter G(18.0); G.Reset(0.0); const int N = static_cast<int>(std::lround(0.25 / Dt)); double V = 0.0; for (int I = 0; I < N; ++I) V = G.Update(60.0, 0.25 / N); return V; };       // 0.25 s in N equal steps
	HTS_CHECK_NEAR(Run(1.0 / 144.0), Run(1.0 / 30.0), 0.05);
	HTS_CHECK_NEAR(Run(1.0 / 60.0), Run(0.05), 0.05);
	// the speed of the needle: about a quarter of a second to 90 %
	std::printf("    needle: %.1f of 60 after 0.1 s, %.1f after 0.25 s\n", Run(0.01) * 0 + [] { NeedleFilter G(18.0); G.Reset(0); double V = 0; for (int I = 0; I < 10; ++I) V = G.Update(60.0, 0.01); return V; }(), Run(0.01));
	HTS_CHECK(Run(0.01) > 0.85 * 60.0 && Run(0.01) < 0.99 * 60.0);
	// bad input
	NeedleFilter B(18.0);
	B.Reset(10.0);
	for (double Dt : { Nan, -1.0, 0.0, 1e9, Inf }) { const double V = B.Update(20.0, Dt); HTS_CHECK(std::isfinite(V) && V >= 10.0 - 1e-9 && V <= 20.0 + 1e-9); }
	const double H = B.Update(Nan, 0.016);                                              // a target that is not a number holds the needle
	HTS_CHECK(std::isfinite(H));
}

// ---- scales -----------------------------------------------------------------------------------------------------------------------------------------------------------------------

HTS_TEST(Cluster_Speed_Scale_Fits_The_Top_Speed_With_Room_And_Round_Steps)
{
	const Scale S = SpeedScale(85.0, false);                                           // the Yak: governed at 85 km/h
	HTS_CHECK_NEAR(S.Max, 120.0, 1e-9);
	HTS_CHECK_NEAR(S.MajorStep, 20.0, 1e-9);
	HTS_CHECK(S.MinorStep > 0.0 && std::fmod(S.MajorStep, S.MinorStep) < 1e-9);
	for (double Top : { 40.0, 60.0, 85.0, 100.0, 130.0, 180.0, 250.0 })
	{
		const Scale T = SpeedScale(Top, false);
		HTS_CHECK(T.Max >= Top + 10.0 - 1e-9);                                           // the needle never pegs at the governed top speed
		HTS_CHECK(T.Max >= 60.0 && T.Max <= 280.0);
		HTS_CHECK(std::fmod(T.Max, T.MajorStep) < 1e-9);
	}
	// mph: 85 km/h = 52.8 mph, scale 80 or 100
	const Scale M = SpeedScale(85.0, true);
	HTS_CHECK(M.Max >= 52.8 + 6.0 && M.Max <= 100.0 + 1e-9);
	HTS_CHECK(std::fmod(M.Max, M.MajorStep) < 1e-9);
	// bad top speed: a sane default scale
	for (double Top : { Nan, -5.0, 0.0, Inf }) { const Scale B = SpeedScale(Top, false); HTS_CHECK(B.Max == 120.0 && B.MajorStep == 20.0); }
}

HTS_TEST(Cluster_Speed_Display_Is_The_Absolute_Value_In_The_Chosen_Unit)
{
	HTS_CHECK_NEAR(SpeedDisplay(10.0, false), 36.0, 1e-9);
	HTS_CHECK_NEAR(SpeedDisplay(-10.0, false), 36.0, 1e-9);                          // reversing shows a positive number, the gear says R
	HTS_CHECK_NEAR(SpeedDisplay(10.0, true), 22.369362920544, 1e-6);
	HTS_CHECK_NEAR(SpeedDisplay(Nan, false), 0.0, 1e-12);
	HTS_CHECK_NEAR(SpeedDisplay(Inf, false), 0.0, 1e-12);
}

HTS_TEST(Cluster_Tacho_Scale_Has_The_Redline_Inside_It)
{
	const Scale T = TachoScale(2100.0);
	HTS_CHECK_NEAR(T.Max, 2500.0, 1e-9);
	HTS_CHECK_NEAR(T.MajorStep, 500.0, 1e-9);
	for (double Red : { 1800.0, 2100.0, 2600.0, 3000.0, 4500.0, 6500.0 })
	{
		const Scale S = TachoScale(Red);
		HTS_CHECK(S.Max >= Red + 200.0 - 1e-9);
		HTS_CHECK(std::fmod(S.Max, S.MajorStep) < 1e-9);
	}
	for (double Red : { Nan, 0.0, -1.0, Inf }) HTS_CHECK(TachoScale(Red).Max == 2500.0);
}

HTS_TEST(Cluster_Tacho_Bands_Follow_The_Real_Engine_Of_The_Vehicle)
{
	// the Yak: idle 600, peak torque 1200, rated 1800, redline 2100
	const std::vector<Band> B = TachoBands(600.0, 1200.0, 1800.0, 2100.0, 2500.0);
	HTS_REQUIRE(B.size() == 4);
	HTS_CHECK(B[0].Kind == BandKind::Idle && B[1].Kind == BandKind::Torque && B[2].Kind == BandKind::Power && B[3].Kind == BandKind::Redline);
	HTS_CHECK(B[0].From <= 600.0 && B[0].To >= 600.0);                                // the idle band holds the idle speed
	HTS_CHECK(B[1].From <= 1200.0 && B[1].To >= 1200.0);                              // the torque band holds the peak torque speed
	HTS_CHECK(B[2].To <= B[3].From + 1e-9 && B[2].From >= B[1].To - 1e-9 - 1.0);     // power below redline, after the torque band
	HTS_CHECK_NEAR(B[3].From, 2100.0, 1e-9);                                          // the red starts AT the redline
	HTS_CHECK_NEAR(B[3].To, 2500.0, 1e-9);                                            // and runs to the end of the scale
	for (size_t I = 0; I < B.size(); ++I) { HTS_CHECK(B[I].From < B[I].To); HTS_CHECK(B[I].From >= 0.0 && B[I].To <= 2500.0 + 1e-9); }
	for (size_t I = 1; I < B.size(); ++I) HTS_CHECK(B[I].From >= B[I - 1].From);       // in order
	// another engine moves the bands (a 1000 / 1600 / 2400 / 2700 car-sized diesel)
	const std::vector<Band> C = TachoBands(900.0, 1600.0, 2400.0, 2700.0, 3000.0);
	HTS_REQUIRE(C.size() == 4);
	HTS_CHECK_NEAR(C[3].From, 2700.0, 1e-9);
	HTS_CHECK(C[1].From <= 1600.0 && C[1].To >= 1600.0);
	// a vehicle without a usable engine (no redline): no bands at all, never a red wedge at 0
	HTS_CHECK(TachoBands(0.0, 0.0, 0.0, 0.0, 2500.0).empty());
	HTS_CHECK(TachoBands(Nan, 1200.0, 1800.0, 2100.0, 2500.0).empty());
	HTS_CHECK(TachoBands(600.0, 1200.0, 1800.0, 2100.0, 2000.0).empty());              // a scale that ends before the redline is a bad scale
}

HTS_TEST(Cluster_Ticks_Are_Where_The_Numbers_Are)
{
	const std::vector<Tick> T = Ticks(120.0, 20.0, 10.0);
	HTS_REQUIRE(!T.empty());
	HTS_CHECK_NEAR(T.front().Value, 0.0, 1e-9);
	HTS_CHECK_NEAR(T.back().Value, 120.0, 1e-9);
	int Majors = 0;
	for (const Tick& K : T) { if (K.bMajor) { ++Majors; HTS_CHECK(K.bLabel); HTS_CHECK_NEAR(std::fmod(K.Value, 20.0), 0.0, 1e-9); } }
	HTS_CHECK_EQ(Majors, 7);                                                           // 0 20 40 60 80 100 120
	HTS_CHECK_EQ(static_cast<int>(T.size()), 13);                                      // a tick every 10
	// no duplicates, strictly increasing
	for (size_t I = 1; I < T.size(); ++I) HTS_CHECK(T[I].Value > T[I - 1].Value);
	// bad scales give no ticks, not an endless loop
	HTS_CHECK(Ticks(0.0, 20.0, 10.0).empty());
	HTS_CHECK(Ticks(120.0, 0.0, 10.0).empty());
	HTS_CHECK(Ticks(120.0, 20.0, 0.0).empty());
	HTS_CHECK(Ticks(Nan, 20.0, 10.0).empty());
	HTS_CHECK(Ticks(1e9, 1.0, 1.0).empty());                                           // a million ticks are not a gauge
}

// ---- texts ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------

HTS_TEST(Cluster_Gear_Text_Auto_Manual_Neutral_And_Reverse)
{
	HTS_CHECK_EQ(GearText(3, true), std::string("D3"));
	HTS_CHECK_EQ(GearText(3, false), std::string("M3"));
	HTS_CHECK_EQ(GearText(9, true), std::string("D9"));
	HTS_CHECK_EQ(GearText(0, true), std::string("N"));
	HTS_CHECK_EQ(GearText(0, false), std::string("N"));
	HTS_CHECK_EQ(GearText(-1, true), std::string("R"));
	HTS_CHECK_EQ(GearText(-2, false), std::string("R"));
	HTS_CHECK_EQ(GearText(1000, true), std::string("D99"));                           // a bad gear number never gives a long string
}

HTS_TEST(Cluster_Key_Help_Is_Shown_For_20_Seconds_Then_Fades_Out)
{
	HTS_CHECK_NEAR(KeyHelpAlpha(0.0), 1.0, 1e-12);
	HTS_CHECK_NEAR(KeyHelpAlpha(19.9), 1.0, 1e-12);
	HTS_CHECK(KeyHelpAlpha(21.0) > 0.0 && KeyHelpAlpha(21.0) < 1.0);
	HTS_CHECK_NEAR(KeyHelpAlpha(22.0), 0.0, 1e-12);
	HTS_CHECK_NEAR(KeyHelpAlpha(600.0), 0.0, 1e-12);
	double Prev = 1.0;
	for (int I = 0; I <= 300; ++I) { const double A = KeyHelpAlpha(I * 0.1); HTS_CHECK(A <= Prev + 1e-12 && A >= 0.0 && A <= 1.0); Prev = A; }
	HTS_CHECK_NEAR(KeyHelpAlpha(-5.0), 1.0, 1e-12);                                    // before the clock starts: visible
	HTS_CHECK_NEAR(KeyHelpAlpha(Nan), 1.0, 1e-12);
}

HTS_TEST(Cluster_Night_Brightness_Dims_At_Night_Not_In_Daylight)
{
	HTS_CHECK_NEAR(NightBrightness(12.0), 1.0, 1e-12);
	HTS_CHECK_NEAR(NightBrightness(9.0), 1.0, 1e-12);
	HTS_CHECK(NightBrightness(0.0) < 0.7 && NightBrightness(0.0) >= 0.4);              // dark enough not to dazzle, readable
	HTS_CHECK(NightBrightness(3.0) < 0.7);
	HTS_CHECK(NightBrightness(18.5) < 1.0 && NightBrightness(18.5) > NightBrightness(21.0));      // a gradual dusk
	HTS_CHECK(NightBrightness(5.5) > NightBrightness(4.0));                           // and dawn
	for (double H : { -3.0, 24.0, 49.0, Nan, Inf }) { const double B = NightBrightness(H); HTS_CHECK(std::isfinite(B) && B >= 0.4 && B <= 1.0); }
	for (int I = 0; I < 2400; ++I) { const double A = NightBrightness(I * 0.01), B = NightBrightness(I * 0.01 + 0.01); HTS_CHECK(std::fabs(A - B) < 0.02); }      // no jump
}

// ---- layout -------------------------------------------------------------------------------------------------------------------------------------------------------------------------

HTS_TEST(Cluster_Layout_Fits_Every_Screen_And_Nothing_Overlaps)
{
	const double Sizes[][2] = { { 1280, 720 }, { 1920, 1080 }, { 2560, 1440 }, { 3840, 2160 }, { 1920, 1200 }, { 2560, 1080 }, { 3440, 1440 }, { 1024, 768 }, { 1280, 1024 }, { 800, 600 }, { 1600, 900 } };
	for (const auto& Sz : Sizes)
	{
		for (double Ui : { 0.8, 1.0, 1.6 })
		{
			const double W = Sz[0], H = Sz[1];
			const Layout L = MakeLayout(W, H, Ui);
			HTS_CHECK(L.Scale > 0.2 && L.Scale < 4.0);
			const Rect Parts[] = { Bounds(L.Speedo), Bounds(L.Tacho), Bounds(L.Air), Bounds(L.BrakeTemp), Bounds(L.Fuel), L.LampStrip, L.Cargo, L.KeyHelp };
			for (size_t I = 0; I < 8; ++I)
			{
				const bool bOk = Inside(Parts[I], W, H);
				if (!bOk) std::printf("    %.0fx%.0f ui %.1f: part %zu outside the screen (%.0f %.0f %.0f %.0f)\n", W, H, Ui, I, Parts[I].X, Parts[I].Y, Parts[I].W, Parts[I].H);
				HTS_CHECK(bOk);
			}
			for (size_t I = 0; I < 8; ++I) for (size_t J = I + 1; J < 8; ++J)
			{
				const bool bHit = Overlap(Parts[I], Parts[J]);
				if (bHit) std::printf("    %.0fx%.0f ui %.1f: parts %zu and %zu overlap\n", W, H, Ui, I, J);
				HTS_CHECK(!bHit);
			}
			HTS_CHECK(Inside(L.GearBox, W, H) && Inside(L.RangeBox, W, H));
		}
	}
}

HTS_TEST(Cluster_Layout_Scales_With_The_Screen_And_Text_Stays_Readable)
{
	const Layout A = MakeLayout(1920, 1080, 1.0), B = MakeLayout(2560, 1440, 1.0), C = MakeLayout(3840, 2160, 1.0), S = MakeLayout(1280, 720, 1.0);
	std::printf("    speedometer radius: %.0f px at 720p, %.0f at 1080p, %.0f at 1440p, %.0f at 2160p\n", S.Speedo.R, A.Speedo.R, B.Speedo.R, C.Speedo.R);
	HTS_CHECK(A.Speedo.R >= 130.0);                                                    // a big dial at 1080p
	HTS_CHECK_NEAR(B.Speedo.R / A.Speedo.R, 1440.0 / 1080.0, 0.02);                    // it grows with the screen height
	HTS_CHECK_NEAR(C.Speedo.R / A.Speedo.R, 2.0, 0.02);
	HTS_CHECK(S.Speedo.R < A.Speedo.R);
	// the smallest text: at 1080p a label is at least 14 px, the digital speed at least 56 px, at 720p the labels stay over 11 px
	HTS_CHECK(A.LabelPx >= 14.0 && A.SpeedPx >= 54.0 && A.GearPx >= 24.0);
	HTS_CHECK(S.LabelPx >= 11.0);
	HTS_CHECK(B.LabelPx > A.LabelPx);
	// the ui scale of the accessibility settings makes it bigger, within the screen
	const Layout Big = MakeLayout(1920, 1080, 1.4);
	HTS_CHECK(Big.Speedo.R > A.Speedo.R);
	// a narrow screen shrinks the cluster instead of cutting it off
	const Layout Four3 = MakeLayout(1024, 768, 1.0);
	HTS_CHECK(Inside(Bounds(Four3.Tacho), 1024, 768) && Inside(Bounds(Four3.Air), 1024, 768));
	// the cluster is at the bottom centre: the speedometer is the middle of the group
	HTS_CHECK(A.Speedo.Cy > 1080.0 * 0.5);
	HTS_CHECK(std::fabs(A.Tacho.Cx - 1920.0 * 0.5) < 1920.0 * 0.5);
	HTS_CHECK(A.Tacho.Cx < A.Speedo.Cx && A.Speedo.Cx < A.Air.Cx);                     // tacho left, speedometer middle, small gauges right
}

HTS_TEST(Cluster_Layout_Bad_Sizes_Never_Give_Nan)
{
	for (double W : { 0.0, -5.0, Nan, 1.0, 100.0 })
	{
		const Layout L = MakeLayout(W, 1080.0, 1.0);
		HTS_CHECK(std::isfinite(L.Scale) && std::isfinite(L.Speedo.R) && std::isfinite(L.Speedo.Cx));
	}
	const Layout Z = MakeLayout(1920.0, 0.0, 1.0);
	HTS_CHECK(std::isfinite(Z.Scale) && Z.Scale > 0.0);
	const Layout U = MakeLayout(1920.0, 1080.0, Nan);                                  // a bad ui scale is 1
	HTS_CHECK_NEAR(U.Scale, MakeLayout(1920.0, 1080.0, 1.0).Scale, 1e-9);
	const Layout V = MakeLayout(1920.0, 1080.0, 50.0);                                 // an absurd one is clamped
	HTS_CHECK(V.Scale <= MakeLayout(1920.0, 1080.0, 1.6).Scale + 1e-9);
}

// ---- lamps -------------------------------------------------------------------------------------------------------------------------------------------------------------------------

HTS_TEST(Cluster_Lamps_Come_From_The_Real_States_And_Have_Colours_And_Keys)
{
	LampInputs In;
	HTS_CHECK(Lamps(In).empty());                                                      // all quiet: no lamp lights
	In.bEngineOff = true; In.bParkingBrake = true;
	std::vector<Lamp> L = Lamps(In);
	HTS_CHECK(Has(L, LampId::Engine) && Has(L, LampId::Park));
	for (const Lamp& K : L) { HTS_CHECK(!K.Key.empty() && K.Key.rfind("hud.lamp.", 0) == 0 && !K.English.empty()); }
	HTS_CHECK(ColourOf(L, LampId::Engine) == LampColour::Red);
	HTS_CHECK(ColourOf(L, LampId::Park) == LampColour::Red);
	In = LampInputs();
	In.bSpringBrakes = true; In.bLowAir = true; In.bDiffLock = true; In.bTraction = true; In.bWheelspin = true; In.bExhaust = true;
	L = Lamps(In);
	HTS_CHECK(ColourOf(L, LampId::Spring) == LampColour::Red);
	HTS_CHECK(ColourOf(L, LampId::LowAir) == LampColour::Amber);
	HTS_CHECK(ColourOf(L, LampId::DiffLock) == LampColour::Amber);
	HTS_CHECK(ColourOf(L, LampId::Traction) == LampColour::Amber);
	HTS_CHECK(ColourOf(L, LampId::Wheelspin) == LampColour::Amber);
	HTS_CHECK(ColourOf(L, LampId::Exhaust) == LampColour::Blue);
	In = LampInputs();
	In.LightsLevel = 2;                                                                // the sim / signal state: 0 off, 1 low beam, 2 high beam
	L = Lamps(In);
	HTS_CHECK(Has(L, LampId::HighBeam) && !Has(L, LampId::LowBeam) && ColourOf(L, LampId::HighBeam) == LampColour::Blue);
	In.LightsLevel = 1;
	L = Lamps(In);
	HTS_CHECK(Has(L, LampId::LowBeam) && !Has(L, LampId::HighBeam) && ColourOf(L, LampId::LowBeam) == LampColour::Green);
	// the order is stable: dangers first
	In = LampInputs();
	In.bExhaust = true; In.bSpringBrakes = true; In.bLowAir = true; In.bEngineOff = true;
	L = Lamps(In);
	HTS_REQUIRE(L.size() == 4);
	HTS_CHECK(L[0].Colour == LampColour::Red && L[1].Colour == LampColour::Red);
	HTS_CHECK(L[2].Colour == LampColour::Amber && L[3].Colour == LampColour::Blue);
	// bad light levels light nothing
	In = LampInputs(); In.LightsLevel = 7;
	HTS_CHECK(Lamps(In).empty());
	In.LightsLevel = -3;
	HTS_CHECK(Lamps(In).empty());
}

HTS_TEST(Cluster_Indicators_Blink_At_1_5_Hz_And_Hazards_Do_Both)
{
	// 1.5 Hz, 50 % duty (the usual 90 flashes a minute)
	int On = 0;
	for (int I = 0; I < 2000; ++I) if (IndicatorOn(I * 0.001)) ++On;       // 2 s = 3 whole cycles
	HTS_CHECK(On > 980 && On < 1020);
	HTS_CHECK(IndicatorOn(0.0));                                                       // the first moment is lit
	int Flips = 0; bool Prev = IndicatorOn(0.0);
	for (int I = 1; I <= 6000; ++I) { const bool B = IndicatorOn(I * 0.001); if (B != Prev) ++Flips; Prev = B; }
	HTS_CHECK(Flips >= 17 && Flips <= 19);                                              // 6 s = 9 cycles = 18 flips
	HTS_CHECK(IndicatorOn(Nan) && IndicatorOn(-1.0));                                  // a bad clock shows steady light, not nothing
}

HTS_TEST(Cluster_Fuel_And_Gauge_Warning_Zones)
{
	// the air gauge: 0 .. 10 bar, red under 4.1 (the warning), the needle value is the real pressure
	HTS_CHECK_NEAR(AirScaleMax(), 10.0, 1e-12);
	HTS_CHECK(AirRedBelow() > 4.0 && AirRedBelow() < 4.2);
	// the brake temperature: 0 .. 600 C, amber from 350, red from 450 (fade)
	HTS_CHECK(BrakeTempAmberFrom() >= 300.0 && BrakeTempRedFrom() > BrakeTempAmberFrom() && BrakeTempScaleMax() >= BrakeTempRedFrom() + 50.0);
	// fuel: red under a fifth (the economy's LowFuel level)
	HTS_CHECK_NEAR(FuelRedBelow(), 0.2, 1e-12);
	HTS_CHECK_NEAR(Fraction(5.0, 10.0), 0.5, 1e-12);
	HTS_CHECK_NEAR(Fraction(5.0, 0.0), 0.0, 1e-12);
	HTS_CHECK_NEAR(Fraction(Nan, 10.0), 0.0, 1e-12);
	HTS_CHECK_NEAR(Fraction(50.0, 10.0), 1.0, 1e-12);
	HTS_CHECK_NEAR(Fraction(-5.0, 10.0), 0.0, 1e-12);
}

// ---- 2026-10-27, the first Play: the digital speed was half hidden behind the gear box --------------------------------------------------------------------------------------------------

namespace
{
	double CornerRadius(const Rect& R, double Cx, double Cy)
	{
		double Max = 0.0;
		for (double X : { R.X, R.X + R.W }) for (double Y : { R.Y, R.Y + R.H }) Max = std::fmax(Max, std::sqrt((X - Cx) * (X - Cx) + (Y - Cy) * (Y - Cy)));
		return Max;
	}
}

HTS_TEST(Cluster_Layout_Digital_Speed_Gear_And_Range_Do_Not_Cover_Each_Other_Or_The_Needle_Hub)
{
	for (const auto& Sz : { std::pair<double, double>{ 1280, 720 }, { 1920, 1080 }, { 2560, 1440 }, { 3840, 2160 }, { 1024, 768 }, { 2560, 1080 } })
	{
		const Layout L = MakeLayout(Sz.first, Sz.second, 1.0);
		const double S = L.Scale;
		// the speed number sits in the free gap under the needle hub (the scale ends at 120 degrees), not on the hub
		HTS_CHECK(L.SpeedBox.Y >= L.Speedo.Cy + 10.0 * S);
		HTS_CHECK(L.SpeedBox.Y + L.SpeedBox.H <= L.Speedo.Cy + 100.0 * S);
		HTS_CHECK_NEAR(L.SpeedBox.X + L.SpeedBox.W * 0.5, L.Speedo.Cx, 1e-9);              // centred on the dial
		// everything that is written inside a dial stays inside its circle, clear of the ring
		HTS_CHECK(CornerRadius(L.SpeedBox, L.Speedo.Cx, L.Speedo.Cy) < L.Speedo.R - 8.0 * S);
		HTS_CHECK(CornerRadius(L.RangeBox, L.Speedo.Cx, L.Speedo.Cy) < L.Speedo.R - 8.0 * S);
		HTS_CHECK(CornerRadius(L.GearBox, L.Tacho.Cx, L.Tacho.Cy) < L.Tacho.R - 2.0 * S);
		// and they do not overlap each other
		HTS_CHECK(!Overlap(L.SpeedBox, L.RangeBox));
		HTS_CHECK(!Overlap(L.GearBox, L.SpeedBox) && !Overlap(L.GearBox, L.RangeBox));         // (different dials, but the test pins the intent)
		// the gear box is in the tachometer, the range box in the speedometer
		HTS_CHECK(L.GearBox.X > L.Tacho.Cx - L.Tacho.R && L.GearBox.X + L.GearBox.W < L.Tacho.Cx + L.Tacho.R);
		HTS_CHECK(L.RangeBox.X > L.Speedo.Cx && L.RangeBox.X + L.RangeBox.W < L.Speedo.Cx + L.Speedo.R);
		// the text sizes still fit their boxes
		HTS_CHECK(L.SpeedPx <= L.SpeedBox.H + 1e-9);
		HTS_CHECK(L.GearPx + L.LabelPx * 0.7 <= L.GearBox.H + 1e-9);
	}
}

// ---- 2026-10-27: the mini map in the bottom left corner ---------------------------------------------------------------------------------------------------------------------------------

HTS_TEST(Cluster_Layout_Mini_Map_Is_In_The_Bottom_Left_Corner_Clear_Of_The_Dials)
{
	for (const auto& Sz : { std::pair<double, double>{ 1280, 720 }, { 1920, 1080 }, { 2560, 1440 }, { 3840, 2160 }, { 1024, 768 }, { 2560, 1080 }, { 1280, 1024 }, { 800, 600 } })
	{
		for (double Ui : { 0.8, 1.0, 1.6 })
		{
			const double W = Sz.first, H = Sz.second;
			const Layout L = MakeLayout(W, H, Ui);
			const Rect M = Bounds(L.MiniMap);
			HTS_CHECK(Inside(M, W, H));
			HTS_CHECK(M.X < W * 0.5);                                                         // the left half (bottom left; top left when the screen is too narrow for the dials and the map side by side)
			if (Ui <= 1.0 && W / H > 1.5) HTS_CHECK(M.Y > H * 0.4 && L.MiniMap.R > 110.0 * L.Scale - 1e-9);   // every 16:9 and wider screen at the normal UI scale: bottom left, full size
			const Rect Others[] = { Bounds(L.Speedo), Bounds(L.Tacho), Bounds(L.Air), Bounds(L.BrakeTemp), Bounds(L.Fuel), L.LampStrip, L.Cargo, L.KeyHelp };
			for (size_t I = 0; I < 8; ++I)
			{
				const bool bHit = Overlap(M, Others[I]);
				if (bHit) std::printf("    %.0fx%.0f ui %.1f: the mini map overlaps part %zu\n", W, H, Ui, I);
				HTS_CHECK(!bHit);
			}
			HTS_CHECK(L.MiniMap.R >= 50.0 * L.Scale && L.MiniMap.R <= 130.0 * L.Scale);        // a readable size, not a stamp
			// the big map is bigger, inside the screen, in the middle
			const Rect B = Bounds(L.MapBig);
			HTS_CHECK(Inside(B, W, H));
			HTS_CHECK(L.MapBig.R > L.MiniMap.R * 2.0);
			HTS_CHECK_NEAR(L.MapBig.Cx, W * 0.5, 1e-9);
		}
	}
}

HTS_TEST(Cluster_Gear_Flag_Says_Why_The_Automatic_Holds_Or_Drops_A_Gear)
{
	// producer 2026-10-28 (cab view): "D6 AUTOMATIC" at 23 km/h on a steep climb says nothing of what the box is doing. A small flag next to the gear: HOLD (the grade hold keeps the gear), KICKDOWN, ENG BRAKE
	GearFlagIn In;
	In.bAutomatic = true;
	HTS_CHECK(GearFlagOf(In) == GearFlag::None);                                         // a quiet drive: no flag
	In.bHold = true;
	HTS_CHECK(GearFlagOf(In) == GearFlag::Hold);
	In.bEngineBrake = true;
	HTS_CHECK(GearFlagOf(In) == GearFlag::Hold);                                         // one flag at a time: the box's own state first ...
	In.bKickdown = true;
	HTS_CHECK(GearFlagOf(In) == GearFlag::Kickdown);                                     // ... and a kickdown over everything
	GearFlagIn Brake;
	Brake.bAutomatic = true; Brake.bEngineBrake = true;
	HTS_CHECK(GearFlagOf(Brake) == GearFlag::EngineBrake);
	// the manual gearbox has no hold and no kickdown (the driver chooses), only the engine brake
	GearFlagIn Man = In;
	Man.bAutomatic = false;
	HTS_CHECK(GearFlagOf(Man) == GearFlag::EngineBrake);
	Man.bEngineBrake = false;
	HTS_CHECK(GearFlagOf(Man) == GearFlag::None);
	// the words: a key of the UI table and the English fallback, all different, all short
	const GearFlag All[3] = { GearFlag::Hold, GearFlag::Kickdown, GearFlag::EngineBrake };
	for (int I = 0; I < 3; ++I)
	{
		HTS_CHECK(std::string(GearFlagKey(All[I])).rfind("hud.flag_", 0) == 0);
		HTS_CHECK(std::string(GearFlagEnglish(All[I])).size() >= 4 && std::string(GearFlagEnglish(All[I])).size() <= 10);
		for (int J = I + 1; J < 3; ++J) HTS_CHECK(std::string(GearFlagKey(All[I])) != GearFlagKey(All[J]) && std::string(GearFlagEnglish(All[I])) != GearFlagEnglish(All[J]));
	}
	HTS_CHECK_EQ(std::string(GearFlagEnglish(GearFlag::Hold)), std::string("HOLD"));
	HTS_CHECK_EQ(std::string(GearFlagEnglish(GearFlag::Kickdown)), std::string("KICKDOWN"));
	HTS_CHECK_EQ(std::string(GearFlagEnglish(GearFlag::EngineBrake)), std::string("ENG BRAKE"));
	HTS_CHECK(std::string(GearFlagKey(GearFlag::None)).empty() && std::string(GearFlagEnglish(GearFlag::None)).empty());
}

HTS_TEST(Cluster_Fit_Text_Px_Shrinks_A_Message_That_Is_Wider_Than_The_Screen)
{
	// scan of the HUD at 720p / 800x600: the big prompts are 44 px x the scale; the longest English line ("ENGINE OFF - press the clutch (Q) and HOLD E") and the toll refusal did not fit a small window
	HTS_CHECK_NEAR(FitTextPx(44.0, 800.0, 1000.0), 44.0, 1e-9);                          // fits: untouched
	HTS_CHECK_NEAR(FitTextPx(44.0, 1200.0, 900.0), 33.0, 1e-9);                          // 25 % too wide: 25 % smaller letters
	HTS_CHECK_NEAR(FitTextPx(44.0, 1200.0, 1200.0), 44.0, 1e-9);                         // exactly fitting
	HTS_CHECK(FitTextPx(44.0, 5000.0, 100.0) >= 12.0);                                   // never a speck: the floor (the text then runs off the edge, which beats an unreadable one)
	HTS_CHECK_NEAR(FitTextPx(8.0, 5000.0, 100.0), 8.0, 1e-9);                            // a size that is already under the floor is left alone
	// bad numbers: the size asked for
	HTS_CHECK_NEAR(FitTextPx(44.0, std::nan(""), 900.0), 44.0, 1e-9);
	HTS_CHECK_NEAR(FitTextPx(44.0, 1200.0, std::nan("")), 44.0, 1e-9);
	HTS_CHECK_NEAR(FitTextPx(44.0, 0.0, 900.0), 44.0, 1e-9);
	HTS_CHECK_NEAR(FitTextPx(44.0, 1200.0, -5.0), 44.0 > 12.0 ? 12.0 : 44.0, 1e-9);     // no room at all: the floor
	// a layout sweep: for every window size the longest prompt at the scale of MakeLayout fits after the call
	const double Sizes[][2] = { { 800, 600 }, { 1024, 768 }, { 1280, 720 }, { 1920, 1080 }, { 2560, 1080 }, { 3440, 1440 }, { 3840, 2160 } };
	for (const auto& S : Sizes)
	{
		const Layout L = MakeLayout(S[0], S[1], 1.0);
		const double Px = 44.0 * L.Scale, Width = 44.0 * 0.55 * 46.0 * L.Scale;            // 46 letters of about 0.55 em
		const double Fit = FitTextPx(Px, Width, S[0] * 0.94 - 72.0 * L.Scale);
		HTS_CHECK_MSG(Width * (Fit / Px) <= S[0] * 0.94 - 72.0 * L.Scale + 1e-6 || Fit <= 12.0 + 1e-9, "window " + HtsTest::Show(S[0]) + " x " + HtsTest::Show(S[1]));
	}
}
