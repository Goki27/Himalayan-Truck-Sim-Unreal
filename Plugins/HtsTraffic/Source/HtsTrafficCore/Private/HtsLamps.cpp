#include "HtsLamps.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

namespace Hts
{
	namespace
	{
		bool Finite(double X) { return std::isfinite(X); }
		constexpr double AutoOnLux = 1000.0, AutoOffLux = 7000.0;   // R48 Annex 13
		constexpr double AutoOffAfterS = 5.0;                        // R48 Annex 13: OFF after more than 5 s (at most 300 s) of daylight
		constexpr double FogOnBelowM = 300.0;                        // R48 6.2.7.7 allows fog; the level is the traffic's (HeadlightsByLight), a design value
		constexpr double BlinkPeriodS = 60.0 / 90.0;                 // R48 6.5.9: 90 +- 30 flashes a minute; half the period lit
		double Rad(double Deg) { return Deg * Pi / 180.0; }
	}

	double DaylightOfLux(double Lux)
	{
		constexpr double Night = 3.0, Day = 30000.0;                 // the sky's own scale (HtsEnv::DaylightFromSceneLux)
		if (!(Lux > Night)) return 0.0;
		if (Lux >= Day) return 1.0;
		return std::log10(Lux / Night) / std::log10(Day / Night);
	}

	void StepPlayerLamps(const LampInput& In, LampState& S)
	{
		if (!(In.Dt > 0.0) || !Finite(In.Dt)) return;

		// the automatic dipped beam: dark (or no light value) switches it on at once, daylight off only after AutoOffAfterS without a break
		if (!In.bIgnition) { S.bAutoOn = false; S.BrightSeconds = 0.0; }
		else
		{
			const bool bDark = std::isnan(In.Daylight01) || In.Daylight01 < DaylightOfLux(AutoOnLux) || (Finite(In.FogVisibilityM) && In.FogVisibilityM < FogOnBelowM); // NaN: no value, dark is safe; +inf is day
			const bool bBright = !bDark && In.Daylight01 > DaylightOfLux(AutoOffLux);
			S.BrightSeconds = bBright ? S.BrightSeconds + In.Dt : 0.0;
			if (bDark) S.bAutoOn = true;
			else if (S.BrightSeconds > AutoOffAfterS) S.bAutoOn = false;
		}
		S.bMain = In.Headlights == 2;
		S.bDipped = S.bAutoOn || In.Headlights == 1 || S.bMain;      // R48 6.2.7.2: the dipped beam may stay on with the main
		S.bPosition = S.bDipped || S.bMain;                          // R48 5.12
		S.bStop = In.bServiceBrake && In.bIgnition;                  // R48 6.7.7.1 / 6.7.7.2

		// indicators (need the ignition) and hazards (do not): the first flash at once, then the period from that moment
		const int What = In.bHazards ? 2 : (In.bIgnition && (In.Indicator == -1 || In.Indicator == 1) ? In.Indicator : 0);
		if (What != S.Blinking || In.Time < S.BlinkFrom) { S.Blinking = What; S.BlinkFrom = In.Time; } // a clock that went back starts the blink anew
		bool bLit = false;
		if (What != 0 && Finite(In.Time) && Finite(S.BlinkFrom))
		{
			const double Cycles = std::max(0.0, In.Time - S.BlinkFrom) / BlinkPeriodS;
			bLit = Cycles - std::floor(Cycles) < 0.5;
		}
		S.bIndicatorLeft = bLit && (What == -1 || What == 2);
		S.bIndicatorRight = bLit && (What == 1 || What == 2);
	}

	LampState LampOverride(const LampState& S, int Mode)
	{
		LampState Out = S;
		if (Mode == 0) { Out.bDipped = Out.bMain = Out.bPosition = Out.bStop = Out.bIndicatorLeft = Out.bIndicatorRight = false; }
		else if (Mode == 1) { Out.bDipped = true; Out.bPosition = true; }
		else if (Mode == 2) { Out.bDipped = true; Out.bMain = true; Out.bPosition = true; }   // the main beam held, without a key (the fog A/B)
		return Out;
	}

	BeamShape DippedBeam(double LampHeightM)
	{
		// R112 class B: 75L / 50L (left-hand traffic) at least 10,100 cd, zone I under twice 50L: a 20,000 cd peak just under the cut-off. Aim:
		// R48 6.2.6.1.2, the middle of the initial-aim band for the lamp's height; the cut-off meets the road at about 70 m. Drawn out to where the
		// peak falls under 1 lux (sqrt(20,000) = 141 m). A halogen lamp.
		BeamShape B;
		B.Candela = 20000.0;
		const double AimPct = Finite(LampHeightM) && LampHeightM > 1.0 ? 1.75 : 1.25;
		B.AimDownDeg = std::atan(AimPct / 100.0) * 180.0 / Pi;
		B.RangeM = 140.0; B.Kelvin = 3200.0;
		return B;
	}

	BeamShape MainBeam()
	{
		// R112 class B: Imax 40,500 .. 215,000 cd, H-2.5 at least 20,300, H-5 at least 5,100 cd, the maximum on the horizon (HV in the 80 % isolux);
		// R48 6.1.9.1: both together at most 430,000 cd. A 75,000 cd lobe a lamp (plus the dipped beam under it), drawn out to 1 lux (274 m).
		BeamShape B;
		B.Candela = 75000.0; B.AimDownDeg = 0.0; B.RangeM = 270.0; B.Kelvin = 3200.0;
		return B;
	}

	namespace
	{
		/** UMTRI-2003-37 (Schoettle, Sivak, Flannagan, Kosmatka, Nov 2003) Table 4: the sales-weighted median of 20 European halogen low beams (12.8 V,
		 *  the left lamp), candela at 1 .. 5 deg down and 45 deg left .. 45 deg right, written for RIGHT-hand traffic (the kerb is the data's right),
		 *  the cut-off line (half of the rise) at 0.85 D. The PDF the producer saved, checked 30 Oct (claude_temp/sky_p5/refs/UMTRI-2003-37.pdf). */
		constexpr int UmRows = 6, UmCols = 45;
		constexpr double UmLineDownDeg = 0.85, UmPeakCd = 17250.0;
		const double UmDown[UmRows] = { 1.0, 1.5, 2.0, 3.0, 4.0, 5.0 };
		const double UmRight[UmCols] = { -45, -40, -35, -30, -25, -20, -15, -10, -9, -8, -7, -6, -5, -4.5, -4, -3.5, -3, -2.5, -2, -1.5, -1, -0.5, 0,
			0.5, 1, 1.5, 2, 2.5, 3, 3.5, 4, 4.5, 5, 6, 7, 8, 9, 10, 15, 20, 25, 30, 35, 40, 45 };
		const double UmCd[UmRows][UmCols] = {
			{ 18, 23, 34, 66, 140, 222, 343, 858, 1087, 1303, 1548, 1939, 2226, 2435, 2773, 3080, 3317, 3606, 3909, 4303, 4829, 5678, 7744,
			  10418, 13340, 14238, 14134, 13278, 11974, 10568, 8604, 7041, 6129, 4925, 4177, 3431, 2614, 2046, 805, 374, 184, 78, 40, 12, 6 },
			{ 19, 23, 42, 87, 243, 463, 1026, 2436, 3093, 3743, 4641, 5189, 6291, 6563, 7364, 8362, 8653, 9187, 9874, 10615, 12409, 12675, 14242,
			  15185, 16848, 16582, 15552, 14166, 13119, 11891, 10502, 9244, 7760, 6239, 5083, 4285, 3000, 2373, 1172, 496, 179, 86, 44, 12, 7 },
			{ 20, 28, 45, 105, 341, 714, 1663, 3702, 4294, 5022, 5394, 6228, 7748, 8529, 9397, 10211, 10905, 11736, 12599, 13716, 14302, 14482, 16128,
			  17250, 16410, 15291, 14418, 13589, 12543, 11683, 11033, 9952, 8830, 7254, 6132, 5300, 4196, 3382, 1812, 580, 269, 102, 52, 12, 7 },
			{ 25, 32, 48, 134, 437, 1141, 2396, 4131, 5018, 5701, 6075, 6647, 7379, 7808, 8286, 8882, 9378, 9740, 10003, 9994, 10008, 10925, 10709,
			  10310, 10145, 10099, 10333, 10285, 9780, 9063, 8390, 8038, 7842, 6715, 5876, 5188, 4737, 4466, 2152, 708, 326, 141, 57, 13, 5 },
			{ 18, 47, 57, 191, 516, 1301, 2373, 3443, 3733, 4165, 4336, 4638, 4926, 5208, 5395, 5568, 5642, 5719, 5891, 6089, 6423, 6369, 6248,
			  6174, 6288, 6205, 6026, 5862, 5811, 5743, 5585, 5419, 5298, 4756, 4197, 4061, 3805, 3599, 2282, 931, 370, 171, 55, 13, 5 },
			{ 24, 41, 75, 207, 601, 1384, 2190, 2756, 2941, 3081, 3099, 3425, 3693, 3779, 3801, 3832, 3838, 4037, 4091, 4032, 3917, 3856, 3920,
			  4014, 3983, 4065, 4210, 4239, 4222, 4200, 4175, 4096, 3977, 3694, 3462, 3133, 2914, 2801, 1794, 944, 356, 148, 63, 12, 5 },
		};
		/** The median lamp at DownDeg under the axis and RightDeg in the data's own frame (right-hand traffic), divided by its peak. Past 5 D the
		 *  fall-off of the last degree carries on (e-fold 2.2 deg, class E: the report prints 5 D at most); past 45 deg aside (6-24 cd measured
		 *  there) it fades to 0 at 60 deg (class D), so the spot's cone holds all of it. */
		double UmtriShare(double DownDeg, double RightDeg)
		{
			const double A = std::fabs(RightDeg), Fade = A > 45.0 ? std::max(0.0, (60.0 - A) / 15.0) : 1.0;
			const double Rt = std::clamp(RightDeg, -45.0, 45.0), Dn = std::clamp(DownDeg, UmDown[0], UmDown[UmRows - 1]);
			int C = 0; while (C < UmCols - 2 && UmRight[C + 1] < Rt) ++C;
			int R = 0; while (R < UmRows - 2 && UmDown[R + 1] < Dn) ++R;
			const double U = (Rt - UmRight[C]) / (UmRight[C + 1] - UmRight[C]), V = (Dn - UmDown[R]) / (UmDown[R + 1] - UmDown[R]);
			const double Cd = (UmCd[R][C] * (1 - U) + UmCd[R][C + 1] * U) * (1 - V) + (UmCd[R + 1][C] * (1 - U) + UmCd[R + 1][C + 1] * U) * V;
			const double Tail = DownDeg > UmDown[UmRows - 1] ? std::exp(-(DownDeg - UmDown[UmRows - 1]) / 2.2) : 1.0;
			return Cd / UmPeakCd * Tail * Fade;
		}
	}

	double DippedBeamShare(double ElevDeg, double HeadingDeg, double CutoffDownDeg)
	{
		if (!Finite(ElevDeg) || !Finite(HeadingDeg) || !Finite(CutoffDownDeg)) return 0.0;
		const double H = std::remainder(HeadingDeg, 360.0);
		if (std::fabs(H) >= 90.0) return 0.0;                                      // nothing backwards
		// the cut-off: level on the oncoming side (the right), rising at 15 deg from the middle on the kerb side (the left), at most 1.6 deg up
		const double Line = -CutoffDownDeg + (H < 0.0 ? std::min(-H, 6.0) * std::tan(Rad(15.0)) : 0.0);
		const double Below = Line - ElevDeg;                                       // deg under the cut-off line
		if (Below >= 0.0)
		{
			// 31 Oct: under the line the beam IS the UMTRI-2003-37 median (mirrored for left-hand traffic: our right, the oncoming side, is the
			// data's left), its line at our aim; it replaced a hot spot and a wide Gaussian that were too narrow deep down and too bright at the
			// verges near the line. Between the line and the data's first row (1 D) the first row rises from the line over 0.35 deg.
			const double Down = -ElevDeg - CutoffDownDeg + UmLineDownDeg;
			if (Down >= UmDown[0]) return UmtriShare(Down, -H);
			const auto Rise = [](double B) { const double T = std::clamp(B / 0.35, 0.0, 1.0); return T * T * (3.0 - 2.0 * T); };
			const double BelowAtRow = Line + CutoffDownDeg + UmDown[0] - UmLineDownDeg;   // >= 0.15: the line never sits under the first row
			return UmtriShare(UmDown[0], -H) * Rise(Below) / Rise(BelowAtRow);
		}
		// above the line: the little light R112 wants for the signs (points 1-8), well under zone III's 625 cd
		return 0.012 * std::exp(Below / 5.0) * std::exp(-H * H / (2.0 * 15.0 * 15.0));
	}

	double MainBeamCandela(double ElevDeg, double HeadingDeg, double CutoffDownDeg)
	{
		if (!Finite(ElevDeg) || !Finite(HeadingDeg)) return 0.0;
		const double H = std::remainder(HeadingDeg, 360.0);
		const double Lobe = std::fabs(H) >= 90.0 ? 0.0 : std::exp(-H * H / (2.0 * 3.2 * 3.2) - ElevDeg * ElevDeg / (2.0 * 1.8 * 1.8));
		const double Dipped = DippedBeam(1.0).Candela * DippedBeamShare(ElevDeg, H, CutoffDownDeg);
		return std::min(MainBeam().Candela * Lobe + Dipped, MainBeam().Candela);   // the lobe's top already counts the little dipped light there
	}

	namespace
	{
		double BeamCandela(bool bMain, double E, double H, double Cutoff)
		{
			return bMain ? MainBeamCandela(E, H, Cutoff) : DippedBeam(1.0).Candela * DippedBeamShare(E, H, Cutoff);
		}
	}

	double BeamLumens(bool bMain, double CutoffDownDeg)
	{
		// lumen = the integral of candela over the solid angle, d(omega) = cos(elevation) d(elevation) d(heading)
		constexpr double StepE = 0.05, StepH = 0.25;
		double Sum = 0.0;
		for (double E = -60.0; E <= 30.0; E += StepE)
		{
			const double W = std::cos(Rad(E)) * Rad(StepE) * Rad(StepH);
			for (double H = -90.0; H < 90.0; H += StepH) Sum += BeamCandela(bMain, E, H, CutoffDownDeg) * W;
		}
		return Sum;
	}

	double LensCandela(bool bMain, double CutoffDownDeg)
	{
		return BeamCandela(bMain, 0.0, 10.0, CutoffDownDeg);
	}

	double HeadlampNits(bool bMain, double CutoffDownDeg, double ElevDeg, double HeadingDeg, double LensDiameterCm, double MaxNits)
	{
		if (!Finite(ElevDeg) || !Finite(HeadingDeg) || !Finite(CutoffDownDeg) || !Finite(LensDiameterCm) || !(LensDiameterCm > 0.0) || std::isnan(MaxNits) || !(MaxNits > 0.0)) return 0.0;
		const double H = std::remainder(HeadingDeg, 360.0);
		if (std::fabs(H) >= 90.0) return 0.0;                                      // the lens faces forward: nothing from behind or edge-on
		const double R = 0.005 * LensDiameterCm;
		const double CosOff = std::cos(Rad(ElevDeg)) * std::cos(Rad(H));
		const double Area = Pi * R * R * std::max(CosOff, 0.25);                   // the disc as seen from there (a floor: a lens is a bulging dome, not a flat disc)
		return std::min(std::max(BeamCandela(bMain, ElevDeg, H, CutoffDownDeg), HeadLensFloorCd) / Area, MaxNits);
	}

	double BeamProfile(bool bMain, double CutoffDownDeg, double AxisDownDeg, float* Out)
	{
		if (!Out) return 0.0;
		const int S = ProfileSize;
		std::vector<double> Cd(static_cast<size_t>(S) * S, 0.0);
		double Peak = 0.0;
		// Unreal's lookup (IESLightProfilesCommon.ush): the column is the angle Theta from the light's axis X, the row the angle Phi round it from
		// the light's Y (= Z x X, here the vehicle's right) toward its Z (up). With X pitched P under the nose and Z in the vertical plane, a texel's
		// direction in the lamp's frame (forward, right, up) is cos(Theta) X + sin(Theta) (cos(Phi) Y + sin(Phi) Z). Texel centres at (i + 0.5) / size.
		if (Finite(AxisDownDeg) && AxisDownDeg >= 0.0 && AxisDownDeg <= 180.0)
		{
			const double P = Rad(AxisDownDeg);
			const double Xf = std::cos(P), Xu = -std::sin(P), Zf = std::sin(P), Zu = std::cos(P);
			for (int Y = 0; Y < S; ++Y)
				for (int X = 0; X < S; ++X)
				{
					const double Theta = (X + 0.5) / S * Pi, Phi = ((Y + 0.5) / S - 0.5) * 2.0 * Pi;
					const double Fwd = std::cos(Theta) * Xf + std::sin(Theta) * std::sin(Phi) * Zf;
					const double Right = std::sin(Theta) * std::cos(Phi);
					const double Up = std::cos(Theta) * Xu + std::sin(Theta) * std::sin(Phi) * Zu;
					const double E = std::asin(std::clamp(Up, -1.0, 1.0)) * 180.0 / Pi, H = std::atan2(Right, Fwd) * 180.0 / Pi;
					const double V = BeamCandela(bMain, E, H, CutoffDownDeg);
					Cd[static_cast<size_t>(Y) * S + X] = V;
					Peak = std::max(Peak, V);
				}
		}
		for (size_t I = 0; I < Cd.size(); ++I) Out[I] = Peak > 0.0 ? static_cast<float>(Cd[I] / Peak) : 0.0f;
		return Peak;
	}

	double SpotCandelaAt(const SpotBeam& Beam, double OffAxisDeg)
	{
		if (!Finite(OffAxisDeg)) return 0.0;
		const double CosO = std::cos(Rad(Beam.OuterHalfDeg)), CosI = std::cos(Rad(Beam.InnerHalfDeg));
		const double F = std::clamp((std::cos(Rad(std::fabs(OffAxisDeg))) - CosO) / std::max(CosI - CosO, 1e-9), 0.0, 1.0);
		return Beam.Candela * F * F;
	}

	double RoadLux(const SpotBeam& Beam, double LampHeightM, double AheadM)
	{
		if (!Finite(LampHeightM) || !Finite(AheadM) || LampHeightM <= 0.0 || AheadM <= 0.0) return 0.0;
		const double Down = std::atan(LampHeightM / AheadM) * 180.0 / Pi;
		const double Dist2 = AheadM * AheadM + LampHeightM * LampHeightM;
		if (Dist2 > Beam.RangeM * Beam.RangeM) return 0.0;
		return SpotCandelaAt(Beam, Down - Beam.PitchDownDeg) * (LampHeightM / std::sqrt(Dist2)) / Dist2;
	}

	double LensNits(double Candela)
	{
		if (!Finite(Candela) || Candela <= 0.0) return 0.0;
		return MaxLensNits * Candela / (Candela + 100.0);
	}

	SignalLampLight SignalLampOf(SignalLampKind Kind)
	{
		// R7 6.1.3.1 rear position R1: 4 .. 17 cd; R7 6.1.4.1 stop S1: 60 .. 260 cd; R6 6.1 indicators: category 1 (front) 175 .. 1,000 cd,
		// 2a (rear) 50 .. 500 cd. The light is drawn to where it falls under 1 lux, at most 3.5 m: a glow just behind, not a flood light
		// (design value, after the night pictures of 27 Oct).
		double Cd = 10.0;
		switch (Kind)
		{
		case SignalLampKind::Position: Cd = 10.0; break;
		case SignalLampKind::Stop: Cd = 130.0; break;
		case SignalLampKind::FrontIndicator: Cd = 400.0; break;
		case SignalLampKind::RearIndicator: Cd = 200.0; break;
		}
		return SignalLampLight{ Cd, std::min(std::sqrt(Cd), 3.5) };
	}

	SpotBeam SignalSpot(SignalLampKind Kind)
	{
		// the R7 / R6 intensity along a level axis (toward the driver behind or ahead), full to 5 deg and nothing past 20 deg (R7 asks for
		// the light to +-10 deg up and down, +-15 deg for some lamps): the road under the lamp gets only the cone's edge
		const SignalLampLight L = SignalLampOf(Kind);
		return SpotBeam{ L.Candela, 20.0, 5.0, 0.0, L.RangeM };
	}

	bool PlayerLampLayout(const char* VehicleId, LampLayout& Out)
	{
		if (!VehicleId) return false;
		auto Set = [](double* D, double X, double Y, double Z) { D[0] = X; D[1] = Y; D[2] = Z; };
		// Measured from the lens faces of each body (Hts.Lamps.Debug.ProbePlayerTruckLenses); the models' fronts point along +Y (art_yaw -90),
		// so the vehicle's left is +X. Hts.Lamps.LayoutMatchesTheLenses holds the table against the meshes.
		LampLayout L;
		Set(L.Forward, 0.0, 1.0, 0.0);
		if (!std::strcmp(VehicleId, "heavy_tahr"))
		{
			// the Tahr's own cab (TahrCab, claude_temp/player_cab/truck.py writes these numbers): the outer of the two round lamps each side, the amber lamp above it, the rear lamps on the narrowed bar
			Set(L.HeadL, 93.5, 486.0, 114.0); Set(L.HeadR, -93.5, 486.0, 114.0);
			Set(L.IndFL, 98.5, 486.9, 156.5); Set(L.IndFR, -98.5, 486.9, 156.5);
			Set(L.TailL, 85.6, -442.8, 91.4); Set(L.TailR, -85.6, -442.8, 91.4);
			Set(L.IndRL, 100.4, -442.8, 91.4); Set(L.IndRR, -100.4, -442.8, 91.4);
			L.HeadLensCm = 20.4; L.TailLensCm = 10.0; L.IndicatorLensCm = 9.0;
		}
		else if ((!std::strncmp(VehicleId, "heavy_yak", 9) && (!VehicleId[9] || VehicleId[9] == '_')))
		{
			// round headlamps on the wings, a bumper lamp pair each side (the outer one amber), three-part rear lamps on the frame end
			Set(L.HeadL, 99.7, 426.6, 119.2); Set(L.HeadR, -99.7, 426.6, 119.2);
			Set(L.IndFL, 109.6, 448.3, 92.6); Set(L.IndFR, -109.6, 448.3, 92.6);
			// the same rear lamp, moved by the body: the dump truck carries it high under the tipper, the mixer further forward
			const bool bDump = !std::strcmp(VehicleId, "heavy_yak_dump"), bMixer = !std::strcmp(VehicleId, "heavy_yak_mixer");
			const double RY = bDump ? -324.2 : (bMixer ? -326.3 : -442.8), RZ = bDump ? 130.4 : 91.4;
			Set(L.TailL, 97.1, RY, RZ); Set(L.TailR, -97.1, RY, RZ);
			Set(L.IndRL, 114.0, RY, RZ); Set(L.IndRR, -114.0, RY, RZ);
			L.HeadLensCm = 14.0; L.TailLensCm = 10.0; L.IndicatorLensCm = 9.0;
		}
		else if (!std::strcmp(VehicleId, "heavy_markhor"))
		{
			// rectangular headlamp units in the bumper (35 x 18 cm), indicators on the cab corners, one combination lamp each side at the back
			Set(L.HeadL, 85.5, 345.6, 86.9); Set(L.HeadR, -85.5, 345.6, 86.9);
			Set(L.IndFL, 126.0, 232.7, 150.0); Set(L.IndFR, -126.0, 232.7, 150.0);
			Set(L.TailL, 54.8, -359.3, 94.2); Set(L.TailR, -54.8, -359.3, 94.2);
			Set(L.IndRL, 54.8, -359.3, 94.2); Set(L.IndRR, -54.8, -359.3, 94.2);
			L.HeadLensCm = 28.0; L.TailLensCm = 14.5; L.IndicatorLensCm = 8.0;
		}
		else if (!std::strcmp(VehicleId, "artic_monal"))
		{
			// no lamp material on this model: the headlamps are its flat lens faces (1,015 cm2 each) at the hood corners; the front indicators
			// beside them and the rear lamps at the frame end are ESTIMATES (the model has no faces there), to be replaced by sockets
			Set(L.HeadL, 84.6, 367.9, 119.2); Set(L.HeadR, -84.6, 367.9, 119.2);
			Set(L.IndFL, 105.0, 365.0, 119.2); Set(L.IndFR, -105.0, 365.0, 119.2);
			Set(L.TailL, 60.0, -450.0, 90.0); Set(L.TailR, -60.0, -450.0, 90.0);
			Set(L.IndRL, 75.0, -450.0, 90.0); Set(L.IndRR, -75.0, -450.0, 90.0);
			L.HeadLensCm = 30.0; L.TailLensCm = 10.0; L.IndicatorLensCm = 8.0;
		}
		else return false;
		Out = L;
		return true;
	}
}
