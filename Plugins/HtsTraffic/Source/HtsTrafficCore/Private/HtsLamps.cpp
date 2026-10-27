#include "HtsLamps.h"

#include <algorithm>
#include <cmath>
#include <cstring>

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

	BeamShape DippedBeam(double LampHeightM)
	{
		// R112 class B: 75R and 50R (0.6-0.9 deg down, 1-2 deg right) at least 10,100 cd, zone I under twice 50R: 15,000 cd on the axis.
		// The engine's spot is round: full to 8 deg, nothing past 20 deg (25L/25R at 9 deg keep 13,000 cd > 1,700). Aim: R48 6.2.6.1.2, the
		// middle of the initial-aim band for the lamp's height. Drawn out to where it falls under 1 lux (sqrt(15,000) = 122 m). A halogen lamp.
		BeamShape B;
		B.Candela = 15000.0; B.OuterHalfDeg = 20.0; B.InnerHalfDeg = 8.0;
		const double AimPct = Finite(LampHeightM) && LampHeightM > 1.0 ? 1.75 : 1.25;
		B.AimDownDeg = std::atan(AimPct / 100.0) * 180.0 / Pi;
		B.RangeM = 120.0; B.Kelvin = 3200.0;
		return B;
	}

	BeamShape MainBeam()
	{
		// R112 class B: Imax 40,500 .. 215,000 cd, H-2.5 at least 20,300, H-5 at least 5,100 cd, the maximum on the horizon (HV in the 80 % isolux);
		// R48 6.1.9.1: both together at most 430,000 cd. 75,000 cd a lamp, drawn out to 1 lux (274 m).
		BeamShape B;
		B.Candela = 75000.0; B.OuterHalfDeg = 10.0; B.InnerHalfDeg = 2.5; B.AimDownDeg = 0.0; B.RangeM = 250.0; B.Kelvin = 3200.0;
		return B;
	}

	double BeamCandelaAt(const BeamShape& Beam, double OffAxisDeg)
	{
		if (!Finite(OffAxisDeg)) return 0.0;
		const double CosO = std::cos(Rad(Beam.OuterHalfDeg)), CosI = std::cos(Rad(Beam.InnerHalfDeg));
		const double F = std::clamp((std::cos(Rad(std::fabs(OffAxisDeg))) - CosO) / std::max(CosI - CosO, 1e-9), 0.0, 1.0);
		return Beam.Candela * F * F;
	}

	SignalLampLight SignalLampOf(SignalLampKind Kind)
	{
		// R7 6.1.3.1 rear position R1: 4 .. 17 cd; R7 6.1.4.1 stop S1: 60 .. 260 cd; R6 6.1 indicators: category 1 (front) 175 .. 1,000 cd,
		// 2a (rear) 50 .. 500 cd. The light is drawn to where it falls under 1 lux, at most 8 m (a glow on the road, kept cheap).
		double Cd = 10.0;
		switch (Kind)
		{
		case SignalLampKind::Position: Cd = 10.0; break;
		case SignalLampKind::Stop: Cd = 130.0; break;
		case SignalLampKind::FrontIndicator: Cd = 400.0; break;
		case SignalLampKind::RearIndicator: Cd = 200.0; break;
		}
		return SignalLampLight{ Cd, std::min(std::sqrt(Cd), 8.0) };
	}

	bool PlayerLampLayout(const char* VehicleId, LampLayout& Out)
	{
		if (!VehicleId) return false;
		auto Set = [](double* D, double X, double Y, double Z) { D[0] = X; D[1] = Y; D[2] = Z; };
		// Measured from the lens faces of each body (Hts.Lamps.Debug.ProbePlayerTruckLenses); the models' fronts point along +Y (art_yaw -90),
		// so the vehicle's left is +X. Hts.Lamps.LayoutMatchesTheLenses holds the table against the meshes.
		LampLayout L;
		Set(L.Forward, 0.0, 1.0, 0.0);
		if (!std::strncmp(VehicleId, "heavy_yak", 9) && (!VehicleId[9] || VehicleId[9] == '_'))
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
