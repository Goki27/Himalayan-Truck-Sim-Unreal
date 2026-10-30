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
		/** The intensity of the road in front relative to the plateau under the cut-off line, by degrees under the line. Data: UMTRI-2003-37 Table 4 (20 European halogen low beams, sales-weighted median, 12.8 V): the peak is 2 D below the axis, the
		 *  cut-off line (half of the rise) 0.85 D, so the plateau ends 1.15 D under the line; the points are the mean of the median at 0.5R and at 0, normalised to the peak: 2.5 D .847, 3 D .631, 3.5 D .504, 4 D .373, 4.5 D .304, 5 D .238.
		 *  Beyond the 5 D the report prints, the fall-off of the last degree carries on (e-fold 2.2 deg): an extrapolation, class E. */
		double NearRoadDepth(double Below)
		{
			static const double X[] = { 1.2, 1.65, 2.15, 2.65, 3.15, 3.65, 4.15 };
			static const double Y[] = { 1.0, 0.847, 0.631, 0.504, 0.373, 0.304, 0.238 };
			constexpr int N = 7;
			if (!(Below > X[0])) return 1.0;
			if (Below >= X[N - 1]) return Y[N - 1] * std::exp(-(Below - X[N - 1]) / 2.2);
			for (int I = 1; I < N; ++I)
				if (Below <= X[I]) return Y[I - 1] + (Y[I] - Y[I - 1]) * (Below - X[I - 1]) / (X[I] - X[I - 1]);
			return Y[N - 1];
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
		// across: the hot spot 1.5 deg to the kerb, plus the wide foreground that lights the verges
		// (30 Oct) narrower on the oncoming (right) side: AIS-010 Table 1 caps 50R at 15 lx = 9,375 cd and 75R at 7,500 cd, below the kerb side's minima
		const double Hc = H + 1.5;
		const double Across = 0.85 * std::exp(-Hc * Hc / (Hc > 0.0 ? 28.0 : 50.0)) + 0.15 * std::exp(-H * H / (2.0 * 18.0 * 18.0));
		if (Below >= 0.0)
		{
			// a sharp rise in the first 0.35 deg under the line, full to 1.2 deg, then the road in front falls off slowly
			const double T = std::min(Below / 0.35, 1.0);
			const double Rise = T * T * (3.0 - 2.0 * T);
			// 30 Oct: the road in front falls off as the median low beam of UMTRI-2003-37 does (see NearRoadDepth); it was a design value (4 deg e-fold)
			const double Depth = NearRoadDepth(Below);
			return Rise * Depth * Across;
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

	double BeamProfile(bool bMain, double CutoffDownDeg, float* Out)
	{
		if (!Out) return 0.0;
		// Unreal's lookup (IESLightProfilesCommon.ush) for a light pointing down with its up axis along the nose: the column is the angle from
		// straight down (90 + elevation), the row the angle round it, which is 90 deg less the heading. Texel centres at (i + 0.5) / size.
		const int S = ProfileSize;
		std::vector<double> Cd(static_cast<size_t>(S) * S);
		double Peak = 0.0;
		for (int Y = 0; Y < S; ++Y)
			for (int X = 0; X < S; ++X)
			{
				const double E = (X + 0.5) / S * 180.0 - 90.0;
				const double Round = ((Y + 0.5) / S - 0.5) * 360.0;
				const double V = BeamCandela(bMain, E, 90.0 - Round, CutoffDownDeg);
				Cd[static_cast<size_t>(Y) * S + X] = V;
				Peak = std::max(Peak, V);
			}
		for (size_t I = 0; I < Cd.size(); ++I) Out[I] = Peak > 0.0 ? static_cast<float>(Cd[I] / Peak) : 0.0f;
		return Peak;
	}

	SpotBeam DippedSpot(double LampHeightM)
	{
		// the axis meets the road 12 m ahead, the cone's top edge 0.2 deg over the horizon, full intensity in its inner half (toward the horizon it gives a few hundred cd, about
		// R112's B50 limit of 350); the intensity gives 25 lux on the road 10 m ahead: design values held by Lamps_TheSpotBeamsLightTheRoadSanely
		const double H = Finite(LampHeightM) && LampHeightM > 0.3 ? LampHeightM : 1.0;
		SpotBeam B;
		B.PitchDownDeg = std::atan(H / 12.0) * 180.0 / Pi;
		B.OuterHalfDeg = B.PitchDownDeg + 0.2;
		B.InnerHalfDeg = 0.5 * B.OuterHalfDeg;
		B.RangeM = 60.0;
		B.Candela = 1.0;
		B.Candela = std::min(25.0 / std::max(RoadLux(B, H, 10.0), 1e-9), 40000.0);
		return B;
	}

	SpotBeam MainSpot()
	{
		// R112 class B: Imax 40,500 .. 215,000 cd on the horizon, H-2.5 at least 20,300 and H-5 at least 5,100 cd
		return SpotBeam{ 75000.0, 10.0, 2.5, 0.0, 150.0 };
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

	namespace
	{
		struct LampDir { double X, Y, Z; };
		LampDir DirOf(double ElevDeg, double HeadingDeg)
		{
			const double E = Rad(ElevDeg), H = Rad(HeadingDeg);
			return { std::cos(E) * std::cos(H), std::cos(E) * std::sin(H), std::sin(E) };
		}
		double SpotOne(const BeamSpot& S, const LampDir& D)
		{
			const LampDir A = DirOf(S.ElevDeg, S.HeadingDeg);
			const double CosA = std::clamp(A.X * D.X + A.Y * D.Y + A.Z * D.Z, -1.0, 1.0);
			const double CosO = std::cos(Rad(S.OuterHalfDeg)), CosI = std::cos(Rad(S.InnerHalfDeg));
			const double F = std::clamp((CosA - CosO) / std::max(CosI - CosO, 1e-9), 0.0, 1.0);
			return S.Candela * F * F;
		}
	}

	int HeadlampSpots(bool bMain, double CutoffDownDeg, BeamSpot (&Out)[MaxBeamSpots])
	{
		const double C = Finite(CutoffDownDeg) ? std::clamp(CutoffDownDeg, 0.0, 3.0) : 1.0;
		// each spot's axis sits its outer half-angle under its top edge; the tops follow R112's cut-off for left-hand traffic: lowest on the
		// oncoming side (right), up the 15 deg kink on the kerb side (left). Fitted by Debug_FitTheBeamSpots to R112 class B's points for left-
		// hand traffic (glare B50R / BL / zone III, reach 75L / 50L / 50V, width 25L / 25R, the 75R / 50R and zone I caps; held by
		// Lamps_TheSpotBeamIsR112ClassBForLeftHandTraffic) plus +-20 deg of spread and the road guards. Round cones cannot draw R112's flat
		// zone IV band (2,500 cd under the whole line): 1,000 cd there, and no sign light above the cut-off (points 1-8). Drawn to sqrt(cd) m
		struct Def { double Cd, Outer, Inner, TopAboveCutoff, Heading, RangeM; };
		static const Def Dipped[] = {
			// 30 Oct: refitted to the UMTRI-2003-37 median low beam (Table 4, 20 European lamps) together with the R112 / AIS-010 points: soft edges (inner far under outer), the verges no longer 2-6 times too bright, 8 spots
			// (the first shadowed, the rest shared by both lamps, no shadow). Debug_FitTheBeamSpots with the UMTRI loss; rms ln error 0.57 (a factor 1.8; the old table 1.03 / 2.8), the lamp flux under 1,000 lm in the fit.
			{ 18277.0, 3.00, 1.49, 1.15, -1.50, 140.0 },  // the hot spot toward the kerb: the long reach (75L, 50L, the lane 50-70 m ahead), soft edge
			{ 2287.0, 9.15, 8.48, 0.70, 4.12, 45.0 },     // the oncoming side, wide
			{ 3713.0, 4.45, 4.26, 2.04, -7.40, 45.0 },    // the kerb side, up the kink
			{ 2012.0, 16.30, 9.42, 3.66, -17.17, 45.0 },  // the kerb verge
			{ 2010.0, 13.58, 13.31, 1.39, 12.32, 45.0 },  // the oncoming verge
			{ 1544.0, 4.91, 2.75, 1.40, 3.50, 45.0 },     // the oncoming lane under the line
			{ 5310.0, 3.21, 1.63, 2.42, -5.00, 45.0 },    // the kerb road ahead, close
			{ 1054.0, 5.01, 3.61, 1.20, 1.50, 45.0 },     // the lane in front
		};
		int N = 0;
		for (const Def& D : Dipped)
			Out[N++] = BeamSpot{ D.Cd, D.Outer, D.Inner, -C + D.TopAboveCutoff - D.Outer, D.Heading, D.RangeM };
		// the main beam: its lobe on the horizon (R112 6.3.3 class B) in the hot spot's place (one lamp, its dipped filament off: HV stays in the
		// 80 % isolux), the wide spots stay on (R48 6.2.7.2)
		if (bMain) Out[0] = BeamSpot{ MainBeam().Candela, 6.0, 2.5, 0.0, 0.0, MainBeam().RangeM };
		return N;
	}

	double SpotsCandela(const BeamSpot* Spots, int N, double ElevDeg, double HeadingDeg)
	{
		if (!Spots || N <= 0 || !Finite(ElevDeg) || !Finite(HeadingDeg)) return 0.0;
		const LampDir D = DirOf(ElevDeg, HeadingDeg);
		double Sum = 0.0;
		for (int I = 0; I < N; ++I) Sum += SpotOne(Spots[I], D);
		return Sum;
	}

	double SpotsLumens(const BeamSpot* Spots, int N)
	{
		if (!Spots || N <= 0) return 0.0;
		// lumen = the integral of candela over the solid angle, d(omega) = cos(elevation) d(elevation) d(heading); the spots lie within -45 .. +20 deg up, +-90 deg across
		constexpr double StepE = 0.1, StepH = 0.25;
		double Sum = 0.0;
		for (double E = -45.0; E <= 20.0; E += StepE)
		{
			const double W = std::cos(Rad(E)) * Rad(StepE) * Rad(StepH);
			for (double H = -90.0; H < 90.0; H += StepH) Sum += SpotsCandela(Spots, N, E, H) * W;
		}
		return Sum;
	}

	double SpotsRoadLux(const BeamSpot* Spots, int N, double LampHeightM, double AheadM, double SideM)
	{
		if (!Finite(LampHeightM) || !Finite(AheadM) || !Finite(SideM) || LampHeightM <= 0.0 || AheadM <= 0.0) return 0.0;
		const double Flat2 = AheadM * AheadM + SideM * SideM, Dist2 = Flat2 + LampHeightM * LampHeightM, Dist = std::sqrt(Dist2);
		const double Elev = -std::atan2(LampHeightM, std::sqrt(Flat2)) * 180.0 / Pi, Heading = std::atan2(SideM, AheadM) * 180.0 / Pi;
		double Sum = 0.0;
		for (int I = 0; I < N && Spots; ++I)
			if (Dist <= Spots[I].RangeM) Sum += SpotOne(Spots[I], DirOf(Elev, Heading));
		return Sum * (LampHeightM / Dist) / Dist2;
	}

	int TrafficHeadlampSpots(bool bMain, double CutoffDownDeg, BeamSpot (&Out)[2])
	{
		// both lamps' light in two spots at the middle of the front: the reach and a wide pool, fitted by Debug_FitTheTrafficSpots (no glare at
		// B50R or zone III for the pair, 50L / 50V reach, the road +-12 deg aside); the main beam's lobe takes the reach spot's place
		const double C = Finite(CutoffDownDeg) ? std::clamp(CutoffDownDeg, 0.0, 3.0) : 1.0;
		Out[0] = bMain ? BeamSpot{ 2.0 * MainBeam().Candela, 6.0, 2.5, 0.0, 0.0, 200.0 } : BeamSpot{ 28125.0, 3.91, 3.52, -C + 0.60 - 3.91, -1.5, 140.0 };
		Out[1] = BeamSpot{ 6600.0, 34.5, 32.09, -C + 0.60 - 34.5, 0.0, 40.0 };
		return 2;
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
		if ((!std::strncmp(VehicleId, "heavy_yak", 9) && (!VehicleId[9] || VehicleId[9] == '_')) || !std::strcmp(VehicleId, "heavy_tahr"))          // the Tahr is on the Yak flatbed (D-TRUCK1)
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
